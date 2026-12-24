/* Copyright (C) 2024 DiUS Computing Pty Ltd.
 * Licensed under the Apache 2.0 license.
 *
 * @author J Mattsson <jmattsson@dius.com.au>
 */
#include "picotts.h"
#include "picoapi.h"
#include "picoapid.h"
#include "esp_picorsrc.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
static void *s_arene; static size_t s_arene_n; static volatile bool s_arene_prise;   /* arène partagée, voir picotts_reserve */

// Yep, that's 1.1MB needed by PicoTTS, not counting the resource files which
// we access directly from flash.
#define PICO_MEM_SIZE 1100000
static unsigned picoMemSize;

#define PICOTASK_EXIT  0x0000001u

#define IDLE_WAIT_COUNT 5

static picotts_output_fn outputCb;
static picotts_error_notify_fn errorCb;
static picotts_idle_notify_fn idleCb;

static SemaphoreHandle_t exitLock;
static QueueHandle_t textQ;
static TaskHandle_t picoTask;
static volatile bool stopReq;

static void *picoMemArea;

static pico_System   picoSystem;
static pico_Resource picoTaResource;
static pico_Resource picoSgResource;
static pico_Engine   picoEngine;

static const pico_Char voiceName[] = "PicoVoice";
static const char tag[] = "picotts";


/* SpykOrbe 23/12 : les ressources viennent du pack de modèles (main/bleu_pack.c), lues en place dans la flash.
 * Chaque appel au moteur se fait sous le verrou des écritures flash (voir bleu_pack.h) ; la sortie audio, qui
 * peut attendre, se fait sans lui. */
static const void *taData, *sgData;
static void nolock(void) {}
static void (*lockCb)(void) = nolock, (*unlockCb)(void) = nolock;
void picotts_set_resources(const void *ta, const void *sg, void (*lock)(void), void (*unlock)(void))
{
  taData = ta; sgData = sg;
  lockCb = lock ? lock : nolock; unlockCb = unlock ? unlock : nolock;
}
static const void *find_ta_bin_start() { return taData; }
static const void *find_sg_bin_start() { return sgData; }

// Portable re-implementation of picopal_quick_exp() (Schraudolph's fast exp
// approximation). The original relies on a union + PICO_ENDIANNESS detection
// which doesn't work on Xtensa, so we build the IEEE-754 double explicitly.
//
// Do NOT replace this with the regular exp(): the signal generator relies on
// the approximation's error. E.g. env_spec() sets the DC bin to spect[0] = 0
// and truncates the result to an integer: quick_exp(0) = 0.971 -> 0 (no DC),
// whereas exp(0) = 1.0 -> 1, which leaves a DC component that becomes a DC
// plateau (buzz) during silences once the impulse response is normalized.
picoos_double picoos_quick_exp(const picoos_double y)
{
  int32_t hi = (int32_t)(1512775.3951951856938297995605697f * y) + 1072632447;
  uint64_t bits = (uint64_t)(uint32_t)hi << 32;
  picoos_double result;
  memcpy(&result, &bits, sizeof(result));
  return result;
}


static void esp_pico_err_print(const char *what, int code)
{
  pico_Retstring msg;
  pico_getSystemStatusMessage(picoSystem, code, msg);
  ESP_LOGE(tag, "%s (%i): %s", what, code, msg);
}


static void esp_pico_run(void *)
{
  ESP_LOGI(tag, "Task started");
  bool error = false;
  enum {
    WAITING_FOR_BYTES, WAITING_FOR_OUTPUT
  } state = WAITING_FOR_BYTES;
  unsigned idles = 0;

  while(!error)
  {
    uint32_t flags;
    if (xTaskNotifyWait(0, ~0, &flags, 0) == pdPASS)
    {
      if (flags & PICOTASK_EXIT)
        break;
    }

    uint8_t c;
    while (xQueuePeek(textQ, &c, 0) == pdPASS)
    {
      int16_t processed = 0;
      lockCb();
      int ret = pico_putTextUtf8(picoEngine, &c, 1, &processed);
      unlockCb();
      if (ret)
      {
        esp_pico_err_print("Put text failed, stopping TTS", ret);
        error = true;
        break;
      }
      else
      {
        if (processed)
        {
          xQueueReceive(textQ, &c, 0);
          if (state == WAITING_FOR_BYTES)
            state = WAITING_FOR_OUTPUT;
        }
      }
    }

    switch (state)
    {
      case WAITING_FOR_BYTES:
        if (idles < IDLE_WAIT_COUNT)
        {
          if (++idles == IDLE_WAIT_COUNT && idleCb)
            idleCb();
        }
        vTaskDelay(pdMS_TO_TICKS(100));
        break;
      case WAITING_FOR_OUTPUT:
      {
        int status;
        do {
          int16_t outbuf[128];
          int16_t bytes = 0, type = 0;
          // Note: Only PICO_DATA_PCM_16BIT is defined as output type, so we
          // don't propagate that information. Rather, it's a fixed property.
          lockCb();
          status =
            pico_getData(picoEngine, outbuf, sizeof(outbuf), &bytes, &type);
          unlockCb();
          if (bytes > 0)
            outputCb(outbuf, bytes/2);
        } while (status == PICO_STEP_BUSY && !stopReq);
        if (stopReq)   /* coupée : ne pas calculer le reste de la phrase */
          goto out;
        if (status != PICO_STEP_IDLE)
        {
          esp_pico_err_print("Get data failed, stopping TTS", status);
          error = true;
        }
        else
        {
          state = WAITING_FOR_BYTES;
          idles = 0;
        }
        break;
       }
    }
  }
out:
  ESP_LOGI(tag, "Exiting task");
  if (error && errorCb)   /* avant la fin de la tâche : après vTaskDelete, ce code ne tournait jamais */
    errorCb();
  xSemaphoreGive(exitLock);
  vTaskDelete(NULL);
}


static void esp_pico_cleanup(void)
{
  if (picoTask)
  {
    stopReq = true;
    xTaskNotify(picoTask, PICOTASK_EXIT, eSetBits);
    xSemaphoreTake(exitLock, portMAX_DELAY);
    picoTask = NULL;
  }

  if (picoEngine)
  {
    pico_disposeEngine(picoSystem, &picoEngine);
    pico_releaseVoiceDefinition(picoSystem, voiceName);
    picoEngine = NULL;
  }

  if (picoSgResource)
  {
    esp_pico_unloadResource(picoSystem, &picoSgResource);
    picoSgResource = NULL;
  }

  if (picoTaResource)
  {
    esp_pico_unloadResource(picoSystem, &picoTaResource);
    picoTaResource = NULL;
  }

  if (picoSystem)
  {
    pico_terminate(&picoSystem);
    picoSystem = NULL;
  }

  if (picoMemArea)
  {
    unsigned vierge = 0;
    for (unsigned i = 0; i < picoMemSize; i++) vierge += ((const uint8_t *)picoMemArea)[i] == 0xA5;
    ESP_LOGI(tag, "memoire : %u octets, %u jamais touches", picoMemSize, vierge);
  }
  if (picoMemArea != s_arene) free(picoMemArea);   /* l'arène réservée au démarrage reste (voix + modèle par lettres) */
  picoMemArea = NULL;

  if (textQ)
  {
    vQueueDelete(textQ);
    textQ = NULL;
  }
}


/* SpykOrbe 24/12 soir : une arène de 1,1 Mo réservée au démarrage, avant que Muse ne morcelle la PSRAM.
   La voix s'y crée ; quand elle se tait, le modèle par lettres (main/lettres.c) y compose. Jamais les deux à la fois. */
bool picotts_reserve(void)
{
  if (s_arene) return true;
  size_t blk = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  size_t t = blk > 32768 ? blk - 32768 : 0; if (t > PICO_MEM_SIZE) t = PICO_MEM_SIZE;
  if (t >= 1000000) s_arene = heap_caps_malloc(s_arene_n = t, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  ESP_LOGI(tag, "arène réservée : %u octets (plus grand bloc %u)%s", s_arene ? (unsigned)s_arene_n : 0u, (unsigned)blk, s_arene ? "" : " : refusée");
  return s_arene != NULL;
}
void *picotts_arene_prend(size_t *n)   /* NULL si la voix l'occupe */
{
  if (!s_arene || picoMemArea || s_arene_prise) return NULL;
  s_arene_prise = true; *n = s_arene_n; return s_arene;
}
void picotts_arene_rend(void) { s_arene_prise = false; }
bool picotts_arene_libere(void)   /* rendue au tas (Muse en a besoin) si ni la voix ni le modèle par lettres ne l'occupent */
{
  if (!s_arene || picoMemArea || s_arene_prise) return false;
  heap_caps_free(s_arene); s_arene = NULL; s_arene_n = 0;
  ESP_LOGI(tag, "arène rendue au tas");
  return true;
}
bool picotts_arene_tenue(void) { return s_arene != NULL; }

static bool init_locked(unsigned prio, picotts_output_fn cb, int core);
bool picotts_init(unsigned prio, picotts_output_fn cb, int core)
{
  lockCb();   /* le chargement lit les ressources */
  bool ok = init_locked(prio, cb, core);
  unlockCb();
  return ok;
}

static bool init_locked(unsigned prio, picotts_output_fn cb, int core)
{
  if (!exitLock)
    exitLock = xSemaphoreCreateBinary();

  outputCb = cb;
  stopReq = false;

  if (picoMemArea)
  {
    ESP_LOGE(tag, "already initialized");
    return false;
  }
  /* SpykOrbe 24/12 : la plus grande zone qui tient (plafond 1,1 Mo), le moteur en prend tout sauf 100 000 octets
     pour le système. Au-dessous de 700 000 le moteur ne se crée pas. */
  if (s_arene && s_arene_prise) { ESP_LOGW(tag, "arène prise par le modèle par lettres"); return false; }
  if (s_arene) { extern unsigned picoctrl_engine_size; picoMemArea = s_arene; picoMemSize = s_arene_n; picoctrl_engine_size = s_arene_n - 100000; }
  else {
    extern unsigned picoctrl_engine_size;
    size_t blk = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    size_t t = blk > 32768 ? blk - 32768 : 0; if (t > PICO_MEM_SIZE) t = PICO_MEM_SIZE;
    if (t >= 700000) { picoMemArea = heap_caps_malloc(picoMemSize = t, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); picoctrl_engine_size = t - 100000; }
    ESP_LOGI(tag, "zone %u octets (plus grand bloc %u), moteur %u", (unsigned)t, (unsigned)blk, picoctrl_engine_size);
  }
  if (picoMemArea) memset(picoMemArea, 0xA5, picoMemSize);
  if (!picoMemArea)
  {
    ESP_LOGE(tag, "insufficient memory to initialize picotts");
    return false;
  }

  #define PICO_INIT_CHECK(msg) \
    if (ret != 0) \
    { \
      esp_pico_err_print(msg, ret); \
      esp_pico_cleanup(); \
      return false; \
    }

  int ret = pico_initialize(picoMemArea, picoMemSize, &picoSystem);
  PICO_INIT_CHECK("init failed");

  const void *ta = find_ta_bin_start();
  if (!ta)
  {
    ESP_LOGE(tag, "Unable to find text analysis resource");
    esp_pico_cleanup();
    return false;
  }
  else
    ESP_LOGI(tag, "Loading text analysis resource from %p", ta);

  ret = esp_pico_loadResource(picoSystem, ta, &picoTaResource);
  PICO_INIT_CHECK("Text analysis load failed");

  const void *sg = find_sg_bin_start();
  if (!sg)
  {
    ESP_LOGE(tag, "Unable to find signal generator resource");
    esp_pico_cleanup();
    return false;
  }
  else
    ESP_LOGI(tag, "Loading signal generator resource from %p", sg);

  ret = esp_pico_loadResource(picoSystem, sg, &picoSgResource);
  PICO_INIT_CHECK("Signal generator load failed");

  ret = pico_createVoiceDefinition(picoSystem, voiceName);
  PICO_INIT_CHECK("Voice creation failed");

  pico_Retstring str;

  ret = pico_getResourceName(picoSystem, picoTaResource, str);
  PICO_INIT_CHECK("TA resource name error");
  ret = pico_addResourceToVoiceDefinition(
    picoSystem, voiceName, (const pico_Char *)str);
  PICO_INIT_CHECK("TA resource add failed");

  ret = pico_getResourceName(picoSystem, picoSgResource, str);
  PICO_INIT_CHECK("SG resource name error");
  ret = pico_addResourceToVoiceDefinition(
    picoSystem, voiceName, (const pico_Char *)str);
  PICO_INIT_CHECK("SG resource add failed");

  ret = pico_newEngine(picoSystem, voiceName, &picoEngine);
  PICO_INIT_CHECK("Engine creation failed");

  #undef PICO_INIT_CHECK

  textQ = xQueueCreate(512, sizeof(char));
  if (!textQ)
  {
    ESP_LOGE(tag, "Failed to create input queue");
    esp_pico_cleanup();
    return false;
  }

  if (xTaskCreatePinnedToCore(esp_pico_run, "picotts", 8192, NULL,
        prio, &picoTask, core == -1 ? tskNO_AFFINITY : core)
      != pdPASS)
  {
    ESP_LOGE(tag, "Failed to create task");
    esp_pico_cleanup();
    return false;
  }

  return true;
}


void picotts_add(const char *text, unsigned len)
{
  while(len--)
    xQueueSendToBack(textQ, text++, portMAX_DELAY);
}


void picotts_shutdown(void)
{
  esp_pico_cleanup();

}


void picotts_set_error_notify(picotts_error_notify_fn cb)
{
  errorCb = cb;
}


void picotts_set_idle_notify(picotts_idle_notify_fn cb)
{
  idleCb = cb;
}
