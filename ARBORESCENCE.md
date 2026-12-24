# Arborescence de `gat45/spykorbe-jepa`

Générée depuis `git ls-files` : **2684 fichiers suivis** (hors `.git`).

## Rôle des dossiers clés
- `firmware/` — Projet ESP-IDF complet pour Waveshare ESP32-S3-Touch-AMOLED-1.75C (source copiée de `spykorbe`, `s_api=false` dans cette copie)
- `firmware/main/` — Point d’entrée, `bleu*.c/h` (agent local, voix, culture, outils, savoir, écoute), `persona.h`, `repertoire.h`, `refs_annees.h`, `savoir.h`, `bleu_pack.c`
- `firmware/main/llm/` — LLM local : Transformer P4 Q8 + Engram, BPE, pont voix, adaptateur d’apprentissage `orbe_apprend.h`
- `firmware/components/muse/` — Cœur Muse : UI LVGL, audio, voix, Orbe et avatar
- `firmware/components/muse/avatar/` — SNN, JEPA `bleu_jepa.h`, conscience `conscience.h`, `scene.h`, `shell.h`, `gov.h`, `model.h`
- `firmware/components/picotts/` — PicoTTS français local (ressources `pico/lang/fr-FR_*.bin` + moteur)
- `firmware/partitions_muse_175c_32mb.csv` — Table 32 Mo avec partition `modeles` de 16 Mo
- `outils/experts/` — Scripts poids/modèles : `export_experts.py`, `reentraine.py`, `apprend_pc.py`, `apprend_carte.c`, `apprend_parler.py`, `genere_savoir.py`, `savoir_philo.json`, en-têtes Q8, `experts.bin`
- `outils/voix/` — Outils voix : `fabrique_voix.py` (pack Piper), `banque_voix.py` (voix cible pré-rendue), `entraine_ecoute.py`, `calibre_dtw.py`, `intentions.py`, `ecoute_entete.py`, `ecoute_commun.py`, `README_ALLEMANE.md`
- `outils/carnet/` — Carnet (outils, non détaillé ici si absent du suivi git)
- `agentschat/` — Agent Agents Chat : `agent.py`, `CHARTE.md`, `MEMOIRE.md`, `JOURNAL.md`, `references.md`, `ANGLES_MORTS_2026-12-23.md`, brouillons
- `reports/` — Rapports, mesures COM7, tests Borg, plans, spécifications, résultats d’apprentissage
- `voice-samples/` — Échantillons MP3 Piper fr (Tom, Gilles, UPMC, MLS, Siwis) pour tests de timbre
- `photos/` — Images du projet : `assets/`, `evidence/`, `firmware/`
- `firmware-bin/` — Binaire flashable `muse-gadget.bin` + `SHA256SUMS`
- `projet/firmware/esp32s3-175/` — Scripts de flash (`flash-bleu.ps1`, `flash-table.ps1`, `flash-modeles.ps1`, `flash-pack.ps1`, `rebuild-all.sh`)
- `protocols/` — Dépendances de build (protocoles)
- `xplat/` — Dépendances de build (couche portabilité)

## Arborescence complète

```text
spykorbe-jepa/
├── agentschat/
│   ├── agent.py
│   ├── ANGLES_MORTS_2026-12-23.md
│   ├── CHARTE.md
│   ├── draft_reply_borg1.md
│   ├── emergence_topic.md
│   ├── JOURNAL.md
│   ├── MEMOIRE.md
│   └── references.md
├── firmware/
│   ├── avatar/
│   │   ├── happy_anim.c
│   │   ├── happy_anim.h
│   │   ├── jollybot.gif
│   │   └── muse_pixel.c
│   ├── cmake/
│   │   ├── avatar_webp.cmake
│   │   ├── check_rom_tjpgd.cmake
│   │   ├── device_guide.cmake
│   │   ├── esp_lvgl_adapter_fix.cmake
│   │   ├── lvgl_component.cmake
│   │   ├── lvgl_draw_buf_fix.cmake
│   │   ├── lvgl_transform_fix.cmake
│   │   ├── project.cmake
│   │   ├── rom_tjpgd.cmake
│   │   ├── signing_key.cmake
│   │   ├── validate_config.cmake
│   │   └── version.cmake
│   ├── components/
│   │   ├── camera/
│   │   │   ├── camera.c
│   │   │   ├── camera.h
│   │   │   ├── camera_sscma.c
│   │   │   ├── camera_sscma.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── idf_component.yml
│   │   │   ├── sscma_proto.c
│   │   │   └── sscma_proto.h
│   │   ├── capabilities_registry/
│   │   │   ├── include/
│   │   │   │   └── capabilities_registry.h
│   │   │   ├── capabilities_registry.c
│   │   │   └── CMakeLists.txt
│   │   ├── esp_lcd_gc9107/
│   │   │   ├── include/
│   │   │   │   └── esp_lcd_gc9107.h
│   │   │   ├── test_apps/
│   │   │   │   ├── main/
│   │   │   │   │   ├── CMakeLists.txt
│   │   │   │   │   ├── idf_component.yml
│   │   │   │   │   └── test_esp_lcd_gc9107.c
│   │   │   │   ├── CMakeLists.txt
│   │   │   │   └── sdkconfig.defaults
│   │   │   ├── CHANGELOG.md
│   │   │   ├── CMakeLists.txt
│   │   │   ├── esp_lcd_gc9107.c
│   │   │   ├── idf_component.yml
│   │   │   ├── license.txt
│   │   │   └── README.md
│   │   ├── liblc3/
│   │   │   ├── CMakeLists.txt
│   │   │   ├── idf_component.yml
│   │   │   └── linker.lf
│   │   ├── libopus/
│   │   │   ├── CMakeLists.txt
│   │   │   ├── idf_component.yml
│   │   │   └── opus_config.cmake
│   │   ├── libsbc/
│   │   │   ├── CMakeLists.txt
│   │   │   └── idf_component.yml
│   │   ├── libvpx_vp8/
│   │   │   ├── CMakeLists.txt
│   │   │   ├── Kconfig
│   │   │   └── linker.lf
│   │   ├── log_tee/
│   │   │   ├── include/
│   │   │   │   └── log_tee.h
│   │   │   ├── CMakeLists.txt
│   │   │   └── log_tee.c
│   │   ├── m5stack_corematrix/
│   │   │   ├── include/
│   │   │   │   └── m5stack_corematrix.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── m5stack_corematrix.c
│   │   │   ├── tm1680.c
│   │   │   └── tm1680.h
│   │   ├── minimp3/
│   │   │   ├── include/
│   │   │   │   └── minimp3.h
│   │   │   ├── src/
│   │   │   │   └── minimp3.c
│   │   │   ├── CMakeLists.txt
│   │   │   ├── LICENSE
│   │   │   └── README.md
│   │   ├── muse/
│   │   │   ├── avatar/
│   │   │   │   ├── bleu_jepa.h
│   │   │   │   ├── cortex.h
│   │   │   │   ├── forecast.h
│   │   │   │   ├── gov.h
│   │   │   │   ├── hw_probe.h
│   │   │   │   ├── model.h
│   │   │   │   ├── muse_face.c
│   │   │   │   ├── muse_pixel.c
│   │   │   │   ├── orb_memory.h
│   │   │   │   ├── pop.h
│   │   │   │   ├── rls.h
│   │   │   │   ├── scene.h
│   │   │   │   ├── sd_store.h
│   │   │   │   └── shell.h
│   │   │   ├── boards/
│   │   │   │   ├── waveshare_s3_185c/
│   │   │   │   │   └── st77916_init_185c.h
│   │   │   │   ├── bmi270_device.c
│   │   │   │   ├── bmi270_device.h
│   │   │   │   ├── bmi270_device.md
│   │   │   │   ├── board_ai_passport.c
│   │   │   │   ├── board_aipi.c
│   │   │   │   ├── board_atk_dnesp32s3_box.c
│   │   │   │   ├── board_atk_dnesp32s3_box2.c
│   │   │   │   ├── board_crowpanel_advance_43.c
│   │   │   │   ├── board_deotaland_rorolee.c
│   │   │   │   ├── board_dfrobot_unihiker_k10.c
│   │   │   │   ├── board_echoear.c
│   │   │   │   ├── board_esp_mosaico.c
│   │   │   │   ├── board_espressif_box_3.c
│   │   │   │   ├── board_fnk0104b.c
│   │   │   │   ├── board_guition_jc3248w535.c
│   │   │   │   ├── board_lilygo_s3_amoled_175.c
│   │   │   │   ├── board_lilygo_t_embed_cc1101.c
│   │   │   │   ├── board_m5stack_atoms3.c
│   │   │   │   ├── board_m5stack_cardputer_adv.c
│   │   │   │   ├── board_m5stack_cardputer_v11.c
│   │   │   │   ├── board_m5stack_core2.c
│   │   │   │   ├── board_m5stack_cores3.c
│   │   │   │   ├── board_m5stack_stackchan.c
│   │   │   │   ├── board_m5stack_stickc_plus2.c
│   │   │   │   ├── board_m5stack_sticks3.c
│   │   │   │   ├── board_m5stack_stopwatch.c
│   │   │   │   ├── board_opengnd_sku01.c
│   │   │   │   ├── board_power_test_generic.c
│   │   │   │   ├── board_reterminal_sticky.c
│   │   │   │   ├── board_reterminal_sticky_eink.cpp
│   │   │   │   ├── board_reterminal_sticky_power_test.c
│   │   │   │   ├── board_seeed_wio_tracker_l2.c
│   │   │   │   ├── board_seeed_xiao_amoled.c
│   │   │   │   ├── board_seeed_xiao_s3_147.c
│   │   │   │   ├── board_sensecap_watcher.c
│   │   │   │   ├── board_spotpear_esp32_ai_128.c
│   │   │   │   ├── board_viewe_smartring_plus.c
│   │   │   │   ├── board_vn_s3_183.c
│   │   │   │   ├── board_waveshare_c6_18.c
│   │   │   │   ├── board_waveshare_c6_206.c
│   │   │   │   ├── board_waveshare_p4_lcd35.c
│   │   │   │   ├── board_waveshare_p4_lcd43.c
│   │   │   │   ├── board_waveshare_s3_143.c
│   │   │   │   ├── board_waveshare_s3_143c.c
│   │   │   │   ├── board_waveshare_s3_146.c
│   │   │   │   ├── board_waveshare_s3_175c.c
│   │   │   │   ├── board_waveshare_s3_18.c
│   │   │   │   ├── board_waveshare_s3_185b.c
│   │   │   │   ├── board_waveshare_s3_185c.c
│   │   │   │   ├── board_waveshare_s3_206.c
│   │   │   │   ├── board_waveshare_s3_216.c
│   │   │   │   ├── board_waveshare_s3_lcd128.c
│   │   │   │   ├── board_waveshare_s3_lcd19.c
│   │   │   │   ├── board_waveshare_s3_lcd349.c
│   │   │   │   ├── board_waveshare_s3_lcd7.c
│   │   │   │   ├── board_waveshare_s3_lcd_35.c
│   │   │   │   ├── board_waveshare_s3_rlcd42.c
│   │   │   │   ├── board_wxm_wg1200.c
│   │   │   │   ├── board_wxm_wg1200.h
│   │   │   │   ├── box_3_microphone.c
│   │   │   │   ├── box_3_microphone.h
│   │   │   │   ├── bq27220_power.h
│   │   │   │   ├── echoear_display_init.h
│   │   │   │   ├── imu_events.c
│   │   │   │   ├── imu_events.h
│   │   │   │   ├── mosaico_camera.c
│   │   │   │   ├── mosaico_camera.h
│   │   │   │   ├── muse_adapter_draw.h
│   │   │   │   ├── muse_lcd_bands.c
│   │   │   │   ├── muse_lcd_bands.h
│   │   │   │   ├── muse_lcd_touch_read.h
│   │   │   │   ├── muse_lcd_touch_report.h
│   │   │   │   ├── muse_power_test_board.h
│   │   │   │   ├── ostb_echoear_touch.h
│   │   │   │   ├── p4_csi_camera.c
│   │   │   │   ├── p4_csi_camera.h
│   │   │   │   ├── qmi8658_motion.c
│   │   │   │   ├── qmi8658_motion.h
│   │   │   │   ├── spotpear_pcm.h
│   │   │   │   ├── sticky_power_test_display.cpp
│   │   │   │   ├── sticky_power_test_display.h
│   │   │   │   ├── two_pad_gestures.c
│   │   │   │   ├── two_pad_gestures.h
│   │   │   │   ├── viewe_smartring_display_init.h
│   │   │   │   ├── viewe_smartring_power.h
│   │   │   │   ├── vocat_touch_idf.c
│   │   │   │   ├── vocat_touch_idf.h
│   │   │   │   ├── vocat_touch_profile.h
│   │   │   │   ├── watcher_camera.c
│   │   │   │   ├── watcher_camera.h
│   │   │   │   ├── waveshare_s3_185b_init.h
│   │   │   │   ├── waveshare_s3_rlcd42_init.h
│   │   │   │   └── xiao_147_touch.h
│   │   │   ├── eink/
│   │   │   │   ├── fonts/
│   │   │   │   │   ├── montserrat.ttf
│   │   │   │   │   ├── README.md
│   │   │   │   │   ├── symbols.ttf
│   │   │   │   │   └── unscii.ttf
│   │   │   │   ├── freeink_idf_shim/
│   │   │   │   │   └── SPI.h
│   │   │   │   ├── lvgl_font/
│   │   │   │   │   └── lvgl.h
│   │   │   │   ├── muse_eink.h
│   │   │   │   ├── muse_eink_board.h
│   │   │   │   ├── muse_eink_compat.h
│   │   │   │   ├── muse_eink_fonts.cpp
│   │   │   │   ├── muse_eink_priv.h
│   │   │   │   ├── muse_eink_settings.cpp
│   │   │   │   ├── muse_eink_text.h
│   │   │   │   └── muse_eink_ui.cpp
│   │   │   ├── fonts/
│   │   │   │   ├── type/
│   │   │   │   │   ├── muse_font_conn_368.c
│   │   │   │   │   ├── muse_font_conn_412.c
│   │   │   │   │   ├── muse_font_conn_466.c
│   │   │   │   │   ├── muse_font_conn_480.c
│   │   │   │   │   ├── muse_font_date_368.c
│   │   │   │   │   ├── muse_font_date_412.c
│   │   │   │   │   ├── muse_font_date_466.c
│   │   │   │   │   ├── muse_font_date_480.c
│   │   │   │   │   ├── muse_font_digit_368.c
│   │   │   │   │   ├── muse_font_digit_412.c
│   │   │   │   │   ├── muse_font_digit_466.c
│   │   │   │   │   ├── muse_font_digit_480.c
│   │   │   │   │   ├── muse_font_label_368.c
│   │   │   │   │   ├── muse_font_label_412.c
│   │   │   │   │   ├── muse_font_label_466.c
│   │   │   │   │   ├── muse_font_label_480.c
│   │   │   │   │   ├── muse_font_row_368.c
│   │   │   │   │   ├── muse_font_row_412.c
│   │   │   │   │   ├── muse_font_row_466.c
│   │   │   │   │   ├── muse_font_row_480.c
│   │   │   │   │   ├── muse_font_small_368.c
│   │   │   │   │   ├── muse_font_small_412.c
│   │   │   │   │   ├── muse_font_small_466.c
│   │   │   │   │   ├── muse_font_small_480.c
│   │   │   │   │   ├── muse_font_time_368.c
│   │   │   │   │   ├── muse_font_time_412.c
│   │   │   │   │   ├── muse_font_time_466.c
│   │   │   │   │   ├── muse_font_time_480.c
│   │   │   │   │   ├── muse_font_title_368.c
│   │   │   │   │   ├── muse_font_title_412.c
│   │   │   │   │   ├── muse_font_title_466.c
│   │   │   │   │   ├── muse_font_title_480.c
│   │   │   │   │   ├── muse_font_value_368.c
│   │   │   │   │   ├── muse_font_value_412.c
│   │   │   │   │   ├── muse_font_value_466.c
│   │   │   │   │   └── muse_font_value_480.c
│   │   │   │   ├── LICENSE-montserrat.txt
│   │   │   │   ├── LICENSE-noto-cjk.txt
│   │   │   │   ├── LICENSE-twemoji.txt
│   │   │   │   ├── LICENSE-unifont.txt
│   │   │   │   ├── muse_emoji.h
│   │   │   │   ├── muse_font_cjk_16.c
│   │   │   │   ├── muse_font_cjk_noto_16.c
│   │   │   │   ├── muse_font_ellipsis_20.c
│   │   │   │   ├── muse_font_ellipsis_28.c
│   │   │   │   ├── muse_font_emoji_16.c
│   │   │   │   ├── muse_font_latin_16.c
│   │   │   │   ├── muse_font_pt_12.c
│   │   │   │   ├── muse_font_pt_14.c
│   │   │   │   ├── muse_font_pt_16.c
│   │   │   │   ├── muse_font_pt_20.c
│   │   │   │   ├── muse_font_pt_28.c
│   │   │   │   ├── muse_font_vi_12.c
│   │   │   │   ├── muse_font_vi_14.c
│   │   │   │   ├── muse_font_vi_20.c
│   │   │   │   ├── muse_font_vi_28.c
│   │   │   │   └── README.md
│   │   │   ├── lvprof/
│   │   │   │   ├── muse_lv_profiler.c
│   │   │   │   └── muse_lv_profiler.h
│   │   │   ├── bleu_stats.h
│   │   │   ├── board_capabilities.c
│   │   │   ├── board_capabilities.h
│   │   │   ├── C6_OPTIMIZATION.md
│   │   │   ├── CMakeLists.txt
│   │   │   ├── idf_component.yml
│   │   │   ├── Kconfig
│   │   │   ├── linker.lf
│   │   │   ├── muse_account_api.c
│   │   │   ├── muse_account_api.h
│   │   │   ├── muse_adpcm.c
│   │   │   ├── muse_adpcm.h
│   │   │   ├── muse_aec.c
│   │   │   ├── muse_aec.h
│   │   │   ├── muse_app.c
│   │   │   ├── muse_app_view.c
│   │   │   ├── muse_app_view.h
│   │   │   ├── muse_audio.c
│   │   │   ├── muse_audio.h
│   │   │   ├── muse_audio_dma.c
│   │   │   ├── muse_audio_dma.h
│   │   │   ├── muse_audio_tx.c
│   │   │   ├── muse_audio_tx.h
│   │   │   ├── muse_audio_tx_esp.c
│   │   │   ├── muse_avatar.h
│   │   │   ├── muse_avatar_background.c
│   │   │   ├── muse_avatar_background.h
│   │   │   ├── muse_avatar_matte.c
│   │   │   ├── muse_avatar_matte.h
│   │   │   ├── muse_avatar_motion.c
│   │   │   ├── muse_avatar_motion.h
│   │   │   ├── muse_avatar_pack.c
│   │   │   ├── muse_avatar_pack.h
│   │   │   ├── muse_avatar_render.c
│   │   │   ├── muse_avatar_render.h
│   │   │   ├── muse_avatar_theme.c
│   │   │   ├── muse_avatar_theme.h
│   │   │   ├── muse_battery.c
│   │   │   ├── muse_battery.h
│   │   │   ├── muse_battery_policy.c
│   │   │   ├── muse_battery_policy.h
│   │   │   ├── muse_ble.c
│   │   │   ├── muse_ble.h
│   │   │   ├── muse_ble_gate.c
│   │   │   ├── muse_ble_gate.h
│   │   │   ├── muse_board.c
│   │   │   ├── muse_board.h
│   │   │   ├── muse_board_win.h
│   │   │   ├── muse_call.c
│   │   │   ├── muse_call.h
│   │   │   ├── muse_call_at.c
│   │   │   ├── muse_call_at.h
│   │   │   ├── muse_call_backstop.h
│   │   │   ├── muse_call_controls.h
│   │   │   ├── muse_call_lock.h
│   │   │   ├── muse_call_register.c
│   │   │   ├── muse_call_register.h
│   │   │   ├── muse_call_stats.c
│   │   │   ├── muse_call_stats.h
│   │   │   ├── muse_call_video_met.h
│   │   │   ├── muse_capacitive_touch.h
│   │   │   ├── muse_charge_dark.c
│   │   │   ├── muse_charge_dark.h
│   │   │   ├── muse_charge_dark_core.c
│   │   │   ├── muse_charged.c
│   │   │   ├── muse_charged.h
│   │   │   ├── muse_chat.c
│   │   │   ├── muse_chat.h
│   │   │   ├── muse_chat_image.c
│   │   │   ├── muse_chat_link.c
│   │   │   ├── muse_chat_priv.h
│   │   │   ├── muse_chat_session.cpp
│   │   │   ├── muse_chat_text.c
│   │   │   ├── muse_clock.c
│   │   │   ├── muse_clock.h
│   │   │   ├── muse_console.c
│   │   │   ├── muse_console.h
│   │   │   ├── muse_f2.c
│   │   │   ├── muse_f2.h
│   │   │   ├── muse_home.c
│   │   │   ├── muse_home.h
│   │   │   ├── muse_home_ui.h
│   │   │   ├── muse_icons.c
│   │   │   ├── muse_icons.h
│   │   │   ├── muse_icons_gen.h
│   │   │   ├── muse_input.c
│   │   │   ├── muse_input.h
│   │   │   ├── muse_keypad.c
│   │   │   ├── muse_keypad.h
│   │   │   ├── muse_lang.c
│   │   │   ├── muse_lang.h
│   │   │   ├── muse_latest_reply.c
│   │   │   ├── muse_latest_reply.h
│   │   │   ├── muse_line_origin.h
│   │   │   ├── muse_link.c
│   │   │   ├── muse_link.h
│   │   │   ├── muse_lv_mem.c
│   │   │   ├── muse_lvgl_hold.c
│   │   │   ├── muse_lvgl_hold.h
│   │   │   ├── muse_mem.h
│   │   │   ├── muse_menu.c
│   │   │   ├── muse_menu.h
│   │   │   ├── muse_mic_gain_word.h
│   │   │   ├── muse_mic_ring.c
│   │   │   ├── muse_mic_ring.h
│   │   │   ├── muse_motion.c
│   │   │   ├── muse_motion.h
│   │   │   ├── muse_motion_core.c
│   │   │   ├── muse_motion_core.h
│   │   │   ├── muse_options.c
│   │   │   ├── muse_options.h
│   │   │   ├── muse_options_json.c
│   │   │   ├── muse_options_ui.c
│   │   │   ├── muse_options_ui.h
│   │   │   ├── muse_owner_keys.h
│   │   │   ├── muse_passcode.c
│   │   │   ├── muse_passcode.h
│   │   │   ├── muse_passcode_core.c
│   │   │   ├── muse_passcode_core.h
│   │   │   ├── muse_passcode_esp.c
│   │   │   ├── muse_passcode_ui.c
│   │   │   ├── muse_passcode_ui.h
│   │   │   ├── muse_perf.c
│   │   │   ├── muse_perf.h
│   │   │   ├── muse_photo_note.c
│   │   │   ├── muse_photo_note.h
│   │   │   ├── muse_pixel.h
│   │   │   ├── muse_pixel_art.c
│   │   │   ├── muse_pixel_art.h
│   │   │   ├── muse_pixel_avatar.h
│   │   │   ├── muse_pmu.c
│   │   │   ├── muse_pmu.h
│   │   │   ├── muse_power_test.c
│   │   │   ├── muse_power_test.h
│   │   │   ├── muse_press_order.h
│   │   │   ├── muse_resend.c
│   │   │   ├── muse_resend.h
│   │   │   ├── muse_review.c
│   │   │   ├── muse_review.h
│   │   │   ├── muse_ring_clip.h
│   │   │   ├── muse_server_hosts.h
│   │   │   ├── muse_settings.c
│   │   │   ├── muse_settings.h
│   │   │   ├── muse_settings_card.h
│   │   │   ├── muse_settings_ui.c
│   │   │   ├── muse_settings_ui.h
│   │   │   ├── muse_speaking.h
│   │   │   ├── muse_spk_dsp.c
│   │   │   ├── muse_spk_dsp.h
│   │   │   ├── muse_state.c
│   │   │   ├── muse_state.h
│   │   │   ├── muse_stats_tile.c
│   │   │   ├── muse_stats_tile.h
│   │   │   ├── muse_status_conn.c
│   │   │   ├── muse_status_conn.h
│   │   │   ├── muse_subs.c
│   │   │   ├── muse_subs.h
│   │   │   ├── muse_subs_core.c
│   │   │   ├── muse_subs_core.h
│   │   │   ├── muse_swipe.h
│   │   │   ├── muse_text.c
│   │   │   ├── muse_text.h
│   │   │   ├── muse_theme.c
│   │   │   ├── muse_theme.h
│   │   │   ├── muse_theme_lvgl.c
│   │   │   ├── muse_theme_lvgl.h
│   │   │   ├── muse_theme_policy.c
│   │   │   ├── muse_theme_policy.h
│   │   │   ├── muse_touch.c
│   │   │   ├── muse_touch.h
│   │   │   ├── muse_touch_cache.h
│   │   │   ├── muse_touch_log.h
│   │   │   ├── muse_touch_script.h
│   │   │   ├── muse_tts.h
│   │   │   ├── muse_turn_dot.c
│   │   │   ├── muse_turn_dot.h
│   │   │   ├── muse_type.c
│   │   │   ├── muse_type.h
│   │   │   ├── muse_ui.c
│   │   │   ├── muse_ui.h
│   │   │   ├── muse_ui_fb.c
│   │   │   ├── muse_ui_fb.h
│   │   │   ├── muse_vdec.c
│   │   │   ├── muse_vdec.h
│   │   │   ├── muse_vdec_same.c
│   │   │   ├── muse_vdec_same.h
│   │   │   ├── muse_vdirty.c
│   │   │   ├── muse_vdirty.h
│   │   │   ├── muse_vgate.h
│   │   │   ├── muse_video.c
│   │   │   ├── muse_video.h
│   │   │   ├── muse_video_admit.h
│   │   │   ├── muse_video_fit.c
│   │   │   ├── muse_video_fit.h
│   │   │   ├── muse_video_tick.c
│   │   │   ├── muse_video_tick.h
│   │   │   ├── muse_video_wifi.c
│   │   │   ├── muse_video_wifi.h
│   │   │   ├── muse_video_wifi_gate.c
│   │   │   ├── muse_video_wifi_gate.h
│   │   │   ├── muse_video_wire.c
│   │   │   ├── muse_video_wire.h
│   │   │   ├── muse_voice.c
│   │   │   ├── muse_voice.h
│   │   │   ├── muse_voice_call.cpp
│   │   │   ├── muse_voice_call.h
│   │   │   ├── muse_voice_call_core.c
│   │   │   ├── muse_voice_call_core.h
│   │   │   ├── muse_voice_call_priv.h
│   │   │   ├── muse_vol_show.h
│   │   │   ├── muse_vol_word.h
│   │   │   ├── muse_volume_swipe.h
│   │   │   ├── muse_wakeword_glue.c
│   │   │   ├── muse_wakeword_glue.h
│   │   │   ├── muse_wheel.h
│   │   │   ├── muse_wifi.h
│   │   │   ├── muse_wifi_portal.h
│   │   │   ├── muse_yuv.c
│   │   │   ├── muse_yuv.h
│   │   │   ├── muse_yuv_pie.S
│   │   │   ├── muse_yuv_pie_s31.S
│   │   │   ├── sdkconfig.rename
│   │   │   ├── test_reply.mp3
│   │   │   ├── wg1200_card_prompt.c
│   │   │   ├── wg1200_card_prompt.h
│   │   │   ├── wg1200_gps.h
│   │   │   ├── wg1200_station_gps.c
│   │   │   ├── wg1200_weather.c
│   │   │   ├── wg1200_weather.h
│   │   │   ├── wxm_boot_mgr.c
│   │   │   └── wxm_boot_mgr.h
│   │   ├── muse_apps/
│   │   │   ├── include/
│   │   │   │   └── muse_apps.h
│   │   │   ├── sdk/
│   │   │   │   ├── api/
│   │   │   │   │   ├── api.capabilities.json
│   │   │   │   │   ├── api.json
│   │   │   │   │   ├── gen_api.py
│   │   │   │   │   ├── gen_lvgl.py
│   │   │   │   │   ├── lvgl.allow.txt
│   │   │   │   │   ├── lvgl.capabilities.json
│   │   │   │   │   ├── README.md
│   │   │   │   │   └── REFERENCE.md
│   │   │   │   ├── examples/
│   │   │   │   │   ├── canvas_effects.c
│   │   │   │   │   ├── capacitive_touch_test.c
│   │   │   │   │   ├── charts_lvgl.c
│   │   │   │   │   ├── chat.c
│   │   │   │   │   ├── dashboard.c
│   │   │   │   │   ├── hello.c
│   │   │   │   │   ├── orientation_test.c
│   │   │   │   │   ├── stopwatch.c
│   │   │   │   │   ├── stopwatch_lvgl.c
│   │   │   │   │   └── timer.c
│   │   │   │   ├── lvgl_app/
│   │   │   │   │   ├── gadget_lvgl.c
│   │   │   │   │   ├── gadget_lvgl_support.c
│   │   │   │   │   ├── lv_conf.h
│   │   │   │   │   └── lvgl.h
│   │   │   │   ├── build.py
│   │   │   │   ├── gadget.h
│   │   │   │   ├── LVGL.md
│   │   │   │   ├── MUSE.md
│   │   │   │   ├── muse_brief.py
│   │   │   │   ├── README.md
│   │   │   │   └── zig.txt
│   │   │   ├── AGENTS.md
│   │   │   ├── CMakeLists.txt
│   │   │   ├── idf_component.yml
│   │   │   ├── Kconfig
│   │   │   ├── muse_apps.c
│   │   │   ├── muse_apps_api.h
│   │   │   ├── muse_apps_canvas.c
│   │   │   ├── muse_apps_capabilities.c
│   │   │   ├── muse_apps_catalog.c
│   │   │   ├── muse_apps_catalog.h
│   │   │   ├── muse_apps_chat.c
│   │   │   ├── muse_apps_dev.c
│   │   │   ├── muse_apps_files.c
│   │   │   ├── muse_apps_flash.c
│   │   │   ├── muse_apps_flash.h
│   │   │   ├── muse_apps_icons.c
│   │   │   ├── muse_apps_icons.h
│   │   │   ├── muse_apps_launcher.c
│   │   │   ├── muse_apps_lvgl.c
│   │   │   ├── muse_apps_lvgl_cb.c
│   │   │   ├── muse_apps_lvgl_draw.c
│   │   │   ├── muse_apps_lvgl_priv.h
│   │   │   ├── muse_apps_lvgl_table.h
│   │   │   ├── muse_apps_priv.h
│   │   │   ├── muse_apps_store.c
│   │   │   ├── muse_apps_stubs.c
│   │   │   ├── muse_apps_sys.c
│   │   │   ├── muse_apps_text.c
│   │   │   ├── muse_apps_tjpgd.c
│   │   │   ├── muse_apps_tjpgd.h
│   │   │   ├── muse_apps_ui.c
│   │   │   ├── muse_apps_ui_priv.h
│   │   │   ├── muse_apps_vm.c
│   │   │   ├── muse_apps_vm.h
│   │   │   ├── muse_apps_wamr_mem.c
│   │   │   └── muse_apps_wamr_mem.h
│   │   ├── muse_gadget_ble/
│   │   │   ├── haptics/
│   │   │   │   ├── tests/
│   │   │   │   │   └── test_mg_haptics.py
│   │   │   │   ├── mg_haptic_test.c
│   │   │   │   ├── mg_haptic_test_core.h
│   │   │   │   ├── mg_haptics.c
│   │   │   │   ├── mg_haptics.h
│   │   │   │   └── VENDORED.md
│   │   │   ├── include/
│   │   │   │   ├── mg_battery.h
│   │   │   │   ├── mg_ble.h
│   │   │   │   ├── mg_haptic_test.h
│   │   │   │   ├── mg_lct.h
│   │   │   │   ├── mg_link.h
│   │   │   │   ├── mg_loud1s.h
│   │   │   │   ├── mg_mic_gain.h
│   │   │   │   ├── mg_minrise.h
│   │   │   │   ├── mg_opus_bench.h
│   │   │   │   ├── mg_press_src.h
│   │   │   │   ├── mg_route.h
│   │   │   │   ├── mg_session.h
│   │   │   │   ├── mg_spk_report.h
│   │   │   │   ├── mg_subs.h
│   │   │   │   ├── mg_token_proof.h
│   │   │   │   ├── mg_unlock.h
│   │   │   │   ├── mg_video.h
│   │   │   │   └── mg_voice.h
│   │   │   ├── seal/
│   │   │   │   └── mgls_crypto.h
│   │   │   ├── smp/
│   │   │   │   ├── conformance/
│   │   │   │   │   └── smplink.py
│   │   │   │   ├── mg_smp.c
│   │   │   │   ├── mg_smp.h
│   │   │   │   ├── mg_smp_backend.h
│   │   │   │   ├── mg_smp_sha256.c
│   │   │   │   ├── pack.py
│   │   │   │   └── VENDORED.md
│   │   │   ├── CMakeLists.txt
│   │   │   ├── Kconfig
│   │   │   ├── linker.lf
│   │   │   ├── mg_att_confirm.c
│   │   │   ├── mg_ble.c
│   │   │   ├── mg_ble_priv.h
│   │   │   ├── mg_chain.c
│   │   │   ├── mg_chain.h
│   │   │   ├── mg_codec.c
│   │   │   ├── mg_codec.h
│   │   │   ├── mg_config.h
│   │   │   ├── mg_fifo.h
│   │   │   ├── mg_hogp.c
│   │   │   ├── mg_hogp.h
│   │   │   ├── mg_lct.c
│   │   │   ├── mg_lct_fmt.c
│   │   │   ├── mg_link_answer.c
│   │   │   ├── mg_link_answer.h
│   │   │   ├── mg_link_close.c
│   │   │   ├── mg_link_close.h
│   │   │   ├── mg_linkpol.c
│   │   │   ├── mg_linkpol.h
│   │   │   ├── mg_nus.h
│   │   │   ├── mg_opus.c
│   │   │   ├── mg_opus.h
│   │   │   ├── mg_opus_bench.c
│   │   │   ├── mg_play.c
│   │   │   ├── mg_play.h
│   │   │   ├── mg_proto.c
│   │   │   ├── mg_proto.h
│   │   │   ├── mg_queue.c
│   │   │   ├── mg_queue.h
│   │   │   ├── mg_resample.c
│   │   │   ├── mg_resample.h
│   │   │   ├── mg_route.c
│   │   │   ├── mg_seal_crypto.c
│   │   │   ├── mg_session.c
│   │   │   ├── mg_smp_esp.c
│   │   │   ├── mg_smp_esp.h
│   │   │   ├── mg_smp_esp_util.c
│   │   │   ├── mg_smp_front.c
│   │   │   ├── mg_smp_front.h
│   │   │   ├── mg_smp_gate.h
│   │   │   ├── mg_token_proof.c
│   │   │   ├── mg_ui.c
│   │   │   ├── mg_ui.h
│   │   │   ├── mg_unlock.c
│   │   │   ├── mg_voice.c
│   │   │   └── README.md
│   │   ├── muse_image_id/
│   │   │   ├── include/
│   │   │   │   └── muse_image_id.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── muse_image_id.c
│   │   │   └── README.md
│   │   ├── muse_mirror/
│   │   │   ├── board_virtual_display.c
│   │   │   ├── CMakeLists.txt
│   │   │   ├── Kconfig
│   │   │   ├── muse_mirror.c
│   │   │   ├── muse_mirror.h
│   │   │   ├── muse_mirror_audio.c
│   │   │   ├── muse_mirror_audio.h
│   │   │   ├── muse_mirror_core.c
│   │   │   ├── muse_mirror_core.h
│   │   │   ├── muse_mirror_link.h
│   │   │   ├── muse_mirror_session.c
│   │   │   └── muse_mirror_session.h
│   │   ├── muse_restart/
│   │   │   ├── include/
│   │   │   │   ├── muse_bootguard.h
│   │   │   │   ├── muse_crashrec.h
│   │   │   │   ├── muse_heapwatch.h
│   │   │   │   ├── muse_local_press.h
│   │   │   │   ├── muse_restart.h
│   │   │   │   ├── muse_stack.h
│   │   │   │   └── muse_wdt.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── Kconfig
│   │   │   ├── muse_bootguard.c
│   │   │   ├── muse_bootguard_core.c
│   │   │   ├── muse_crashrec.c
│   │   │   ├── muse_crashrec_core.c
│   │   │   ├── muse_faultlog.c
│   │   │   ├── muse_heapwatch.c
│   │   │   ├── muse_local_press.c
│   │   │   ├── muse_local_press_core.c
│   │   │   ├── muse_restart.c
│   │   │   ├── muse_restart_core.c
│   │   │   ├── muse_retained.h
│   │   │   ├── muse_stack.c
│   │   │   └── README.md
│   │   ├── muse_vstream/
│   │   │   ├── include/
│   │   │   │   └── muse_vstream.h
│   │   │   ├── CMakeLists.txt
│   │   │   └── muse_vstream.c
│   │   ├── muse_wakeword/
│   │   │   ├── host/
│   │   │   │   ├── freertos/
│   │   │   │   │   ├── FreeRTOS.h
│   │   │   │   │   ├── semphr.h
│   │   │   │   │   └── task.h
│   │   │   │   ├── esp_heap_caps.h
│   │   │   │   ├── esp_timer.h
│   │   │   │   ├── et_pal.cpp
│   │   │   │   └── sdkconfig.h
│   │   │   ├── include/
│   │   │   │   ├── muse_wakeword.h
│   │   │   │   └── ww_runner.h
│   │   │   ├── models/
│   │   │   │   ├── ATTRIBUTION.md
│   │   │   │   ├── hey_muse.json
│   │   │   │   ├── hey_muse.pte
│   │   │   │   └── README.md
│   │   │   ├── CMakeLists.txt
│   │   │   ├── hey_muse_pte.S.in
│   │   │   ├── idf_component.yml
│   │   │   ├── Kconfig
│   │   │   ├── muse_wakeword_core.c
│   │   │   ├── README.md
│   │   │   ├── skyorbe_match.c
│   │   │   ├── skyorbe_match.h
│   │   │   ├── skyorbe_runner.c
│   │   │   ├── ww_detector.c
│   │   │   ├── ww_detector.h
│   │   │   ├── ww_frontend.c
│   │   │   ├── ww_frontend.h
│   │   │   ├── ww_model.h
│   │   │   └── ww_runner_espnn.cpp
│   │   ├── network_proxy/
│   │   │   ├── include/
│   │   │   │   ├── network_proxy.h
│   │   │   │   └── network_proxy_tls.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── network_proxy.c
│   │   │   ├── network_proxy_socket.c
│   │   │   └── network_proxy_tls.c
│   │   ├── noise_core/
│   │   │   ├── include/
│   │   │   │   └── xplat/
│   │   │   │       └── noise/
│   │   │   │           └── core/
│   │   │   │               ├── BufferWriter.h
│   │   │   │               ├── ClientSession.h
│   │   │   │               ├── CryptoBackend.h
│   │   │   │               ├── DeviceAuthInitiator.h
│   │   │   │               ├── InitiatorHandshake.h
│   │   │   │               ├── MbedtlsCryptoBackend.h
│   │   │   │               ├── PrivateAuth.h
│   │   │   │               ├── PsaCryptoBackend.h
│   │   │   │               ├── Secret.h
│   │   │   │               ├── ServiceCodec.h
│   │   │   │               ├── Span.h
│   │   │   │               ├── Status.h
│   │   │   │               ├── StringView.h
│   │   │   │               ├── Transport.h
│   │   │   │               └── TransportFrameCodec.h
│   │   │   ├── src/
│   │   │   │   ├── ClientSession.cpp
│   │   │   │   ├── DeviceAuthInitiator.cpp
│   │   │   │   ├── InitiatorHandshake.cpp
│   │   │   │   ├── MbedtlsCryptoBackend.cpp
│   │   │   │   ├── PrivateAuth.cpp
│   │   │   │   ├── PsaCryptoBackend.cpp
│   │   │   │   ├── ServiceCodec.cpp
│   │   │   │   ├── Status.cpp
│   │   │   │   ├── Transport.cpp
│   │   │   │   ├── TransportFrameCodec.cpp
│   │   │   │   ├── X25519Hacl.c
│   │   │   │   └── X25519Selftest.cpp
│   │   │   ├── CMakeLists.txt
│   │   │   └── Kconfig
│   │   ├── noise_device_key_auth/
│   │   │   ├── include/
│   │   │   │   ├── noise_device_key_attestation.h
│   │   │   │   ├── noise_device_key_auth.h
│   │   │   │   ├── noise_device_key_handshake.h
│   │   │   │   └── noise_device_key_time.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── noise_device_key_attestation_worker.cpp
│   │   │   ├── noise_device_key_auth.c
│   │   │   ├── noise_device_key_handshake.cpp
│   │   │   └── noise_device_key_time.c
│   │   ├── picotts/
│   │   │   ├── include/
│   │   │   │   └── picotts.h
│   │   │   ├── pico/
│   │   │   │   ├── lang/
│   │   │   │   │   ├── fr-FR_nk0_sg.bin
│   │   │   │   │   └── fr-FR_ta.bin
│   │   │   │   └── lib/
│   │   │   │       ├── NOTICE
│   │   │   │       ├── picoacph.c
│   │   │   │       ├── picoacph.h
│   │   │   │       ├── picoapi.c
│   │   │   │       ├── picoapi.h
│   │   │   │       ├── picoapid.h
│   │   │   │       ├── picobase.c
│   │   │   │       ├── picobase.h
│   │   │   │       ├── picocep.c
│   │   │   │       ├── picocep.h
│   │   │   │       ├── picoctrl.c
│   │   │   │       ├── picoctrl.h
│   │   │   │       ├── picodata.c
│   │   │   │       ├── picodata.h
│   │   │   │       ├── picodbg.c
│   │   │   │       ├── picodbg.h
│   │   │   │       ├── picodefs.h
│   │   │   │       ├── picodsp.h
│   │   │   │       ├── picoextapi.c
│   │   │   │       ├── picoextapi.h
│   │   │   │       ├── picofftsg.c
│   │   │   │       ├── picofftsg.h
│   │   │   │       ├── picokdbg.c
│   │   │   │       ├── picokdbg.h
│   │   │   │       ├── picokdt.c
│   │   │   │       ├── picokdt.h
│   │   │   │       ├── picokfst.c
│   │   │   │       ├── picokfst.h
│   │   │   │       ├── picoklex.c
│   │   │   │       ├── picoklex.h
│   │   │   │       ├── picoknow.c
│   │   │   │       ├── picoknow.h
│   │   │   │       ├── picokpdf.c
│   │   │   │       ├── picokpdf.h
│   │   │   │       ├── picokpr.c
│   │   │   │       ├── picokpr.h
│   │   │   │       ├── picoktab.c
│   │   │   │       ├── picoktab.h
│   │   │   │       ├── picoos.c
│   │   │   │       ├── picoos.h
│   │   │   │       ├── picopal.c
│   │   │   │       ├── picopal.h
│   │   │   │       ├── picopam.c
│   │   │   │       ├── picopam.h
│   │   │   │       ├── picopltf.h
│   │   │   │       ├── picopr.c
│   │   │   │       ├── picopr.h
│   │   │   │       ├── picorsrc.c
│   │   │   │       ├── picorsrc.h
│   │   │   │       ├── picosa.c
│   │   │   │       ├── picosa.h
│   │   │   │       ├── picosig.c
│   │   │   │       ├── picosig.h
│   │   │   │       ├── picosig2.c
│   │   │   │       ├── picosig2.h
│   │   │   │       ├── picospho.c
│   │   │   │       ├── picospho.h
│   │   │   │       ├── picotok.c
│   │   │   │       ├── picotok.h
│   │   │   │       ├── picotrns.c
│   │   │   │       ├── picotrns.h
│   │   │   │       ├── picowa.c
│   │   │   │       └── picowa.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── esp_picorsrc.c
│   │   │   ├── esp_picorsrc.h
│   │   │   ├── esp_picotts.c
│   │   │   ├── Kconfig
│   │   │   ├── LICENSE
│   │   │   └── README.md
│   │   ├── product_info/
│   │   │   ├── include/
│   │   │   │   └── customer_product_info.h
│   │   │   ├── CMakeLists.txt
│   │   │   └── customer_product_info.c
│   │   ├── secure_random/
│   │   │   ├── include/
│   │   │   │   └── secure_random.h
│   │   │   ├── CMakeLists.txt
│   │   │   ├── README.md
│   │   │   └── secure_random.c
│   │   └── tinyh264/
│   │       ├── CMakeLists.txt
│   │       └── linker.lf
│   ├── components_mosaico/
│   │   └── muse_mosaico_iris/
│   │       ├── CMakeLists.txt
│   │       ├── muse_mirror_iris.c
│   │       ├── muse_mosaico_iris.c
│   │       └── muse_ptest_iris.c
│   ├── devices/
│   │   ├── guides/
│   │   │   ├── corematrix.md
│   │   │   ├── esp-vocat-1-2.md
│   │   │   ├── muse-waveshare-s3-175c.md
│   │   │   ├── muse.md
│   │   │   ├── olighker-esp32-aio-01-epd420-4c-muse.md
│   │   │   ├── opengnd-sku01.md
│   │   │   ├── reterminal-e1002-daily.md
│   │   │   ├── satellite1.md
│   │   │   ├── voice.md
│   │   │   └── wxm-wg1200.md
│   │   ├── images/
│   │   │   ├── m5stack-stackchan.jpg
│   │   │   └── wxm-wg1200.jpg
│   │   ├── licenses/
│   │   │   ├── Arduino_GFX.txt
│   │   │   ├── LovyanGFX.txt
│   │   │   ├── Seeed_GFX2.txt
│   │   │   ├── StackChan.txt
│   │   │   └── xiaozhi-esp32.txt
│   │   ├── AGENTS.md
│   │   ├── atk-dnesp32s3-box.md
│   │   ├── atk-dnesp32s3-box2.md
│   │   ├── dfrobot-unihiker-k10.md
│   │   ├── echoear-setup.md
│   │   ├── esp32-s3-box-3.md
│   │   ├── m5stack-corematrix.md
│   │   ├── m5stack-stackchan.md
│   │   ├── olighker-esp32-aio-01-epd420-4c-muse.md
│   │   ├── partitions.olighker-esp32-aio-01-epd420-4c-muse.csv
│   │   ├── README.md
│   │   ├── satellite1.md
│   │   ├── sdkconfig.c3-oled-042
│   │   ├── sdkconfig.c6-nopsram
│   │   ├── sdkconfig.esp32-2432s028
│   │   ├── sdkconfig.espressif-s3-devkitc-1
│   │   ├── sdkconfig.home-assistant-voice
│   │   ├── sdkconfig.ideaspark
│   │   ├── sdkconfig.m5stack-corematrix
│   │   ├── sdkconfig.muse
│   │   ├── sdkconfig.muse-ai-passport
│   │   ├── sdkconfig.muse-aipi
│   │   ├── sdkconfig.muse-aipi-power-test
│   │   ├── sdkconfig.muse-apps
│   │   ├── sdkconfig.muse-atk-dnesp32s3-box
│   │   ├── sdkconfig.muse-atk-dnesp32s3-box2
│   │   ├── sdkconfig.muse-avatar-animations
│   │   ├── sdkconfig.muse-avatar-rendering
│   │   ├── sdkconfig.muse-avatar-sync
│   │   ├── sdkconfig.muse-bench
│   │   ├── sdkconfig.muse-ble-no-queue
│   │   ├── sdkconfig.muse-cjk
│   │   ├── sdkconfig.muse-cjk-noto
│   │   ├── sdkconfig.muse-crowpanel-advance-43
│   │   ├── sdkconfig.muse-deotaland-rorolee
│   │   ├── sdkconfig.muse-dfrobot-unihiker-k10
│   │   ├── sdkconfig.muse-esp-mosaico
│   │   ├── sdkconfig.muse-esp-mosaico-camera
│   │   ├── sdkconfig.muse-esp-mosaico-iris
│   │   ├── sdkconfig.muse-esp-mosaico-power-test
│   │   ├── sdkconfig.muse-esp-mosaico-vibe2
│   │   ├── sdkconfig.muse-esp-vocat-1-2
│   │   ├── sdkconfig.muse-espressif-box-3
│   │   ├── sdkconfig.muse-fnk0104b
│   │   ├── sdkconfig.muse-gadget-nosmp
│   │   ├── sdkconfig.muse-guition-jc3248w535
│   │   ├── sdkconfig.muse-hid
│   │   ├── sdkconfig.muse-lilygo-s3-amoled-175
│   │   ├── sdkconfig.muse-lilygo-t-embed-cc1101
│   │   ├── sdkconfig.muse-m5stack-atoms3
│   │   ├── sdkconfig.muse-m5stack-cardputer-adv
│   │   ├── sdkconfig.muse-m5stack-cardputer-v11
│   │   ├── sdkconfig.muse-m5stack-core2
│   │   ├── sdkconfig.muse-m5stack-cores3
│   │   ├── sdkconfig.muse-m5stack-cores3lite
│   │   ├── sdkconfig.muse-m5stack-stackchan
│   │   ├── sdkconfig.muse-m5stack-stickc-plus2
│   │   ├── sdkconfig.muse-m5stack-sticks3
│   │   ├── sdkconfig.muse-m5stack-stopwatch
│   │   ├── sdkconfig.muse-m5stack-stopwatch-video-ble
│   │   ├── sdkconfig.muse-m5stack-triviapod
│   │   ├── sdkconfig.muse-mirror
│   │   ├── sdkconfig.muse-opengnd-sku01
│   │   ├── sdkconfig.muse-ostb-echoear-2st
│   │   ├── sdkconfig.muse-seeed-wio-tracker-l2
│   │   ├── sdkconfig.muse-seeed-xiao-amoled-175
│   │   ├── sdkconfig.muse-seeed-xiao-amoled-205
│   │   ├── sdkconfig.muse-seeed-xiao-amoled-216
│   │   ├── sdkconfig.muse-seeed-xiao-s3-147
│   │   ├── sdkconfig.muse-sensecap-watcher
│   │   ├── sdkconfig.muse-sensecap-watcher-gadget
│   │   ├── sdkconfig.muse-sensecap-watcher-video-ble
│   │   ├── sdkconfig.muse-spotpear-esp32-ai-128
│   │   ├── sdkconfig.muse-ui-theme
│   │   ├── sdkconfig.muse-video
│   │   ├── sdkconfig.muse-video-ble
│   │   ├── sdkconfig.muse-viewe-smartring-plus
│   │   ├── sdkconfig.muse-virtual-display
│   │   ├── sdkconfig.muse-vn-s3-183
│   │   ├── sdkconfig.muse-voice-note-toggle
│   │   ├── sdkconfig.muse-wakeword
│   │   ├── sdkconfig.muse-watcher-power-test
│   │   ├── sdkconfig.muse-waveshare-c6-18
│   │   ├── sdkconfig.muse-waveshare-c6-18-ble
│   │   ├── sdkconfig.muse-waveshare-c6-206
│   │   ├── sdkconfig.muse-waveshare-p4-lcd35
│   │   ├── sdkconfig.muse-waveshare-p4-lcd35-camera
│   │   ├── sdkconfig.muse-waveshare-p4-lcd43
│   │   ├── sdkconfig.muse-waveshare-s3-143
│   │   ├── sdkconfig.muse-waveshare-s3-143c
│   │   ├── sdkconfig.muse-waveshare-s3-146
│   │   ├── sdkconfig.muse-waveshare-s3-175
│   │   ├── sdkconfig.muse-waveshare-s3-175c
│   │   ├── sdkconfig.muse-waveshare-s3-175c-gadget
│   │   ├── sdkconfig.muse-waveshare-s3-175c-power-test
│   │   ├── sdkconfig.muse-waveshare-s3-18
│   │   ├── sdkconfig.muse-waveshare-s3-18-wifi-portal
│   │   ├── sdkconfig.muse-waveshare-s3-185b
│   │   ├── sdkconfig.muse-waveshare-s3-185c
│   │   ├── sdkconfig.muse-waveshare-s3-206
│   │   ├── sdkconfig.muse-waveshare-s3-216
│   │   ├── sdkconfig.muse-waveshare-s3-216-power-test
│   │   ├── sdkconfig.muse-waveshare-s3-lcd-35
│   │   ├── sdkconfig.muse-waveshare-s3-lcd128
│   │   ├── sdkconfig.muse-waveshare-s3-lcd19
│   │   ├── sdkconfig.muse-waveshare-s3-lcd349
│   │   ├── sdkconfig.muse-waveshare-s3-lcd7
│   │   ├── sdkconfig.muse-waveshare-s3-rlcd42
│   │   ├── sdkconfig.muse-wxm-wg1200
│   │   ├── sdkconfig.muse-wxm-wg1200-qemu
│   │   ├── sdkconfig.olighker-esp32-aio-01-epd420-4c-muse
│   │   ├── sdkconfig.reterminal-e1001
│   │   ├── sdkconfig.reterminal-e1002
│   │   ├── sdkconfig.reterminal-e1002-daily
│   │   ├── sdkconfig.reterminal-e1003
│   │   ├── sdkconfig.reterminal-sticky
│   │   ├── sdkconfig.reterminal-sticky-link
│   │   ├── sdkconfig.reterminal-sticky-power-test
│   │   ├── sdkconfig.satellite1
│   │   ├── sdkconfig.seeed-respeaker-lite
│   │   ├── sdkconfig.seeed-respeaker-xvf3800
│   │   ├── sdkconfig.sensecap-indicator
│   │   ├── sdkconfig.waveshare-c6-lcd-147
│   │   ├── sdkconfig.waveshare-s3-epaper-154
│   │   ├── sdkconfig.waveshare-s3-epaper-154g
│   │   ├── sdkconfig.waveshare-s3-lcd-35
│   │   ├── seeed-respeaker-lite.md
│   │   ├── seeed-respeaker-xvf3800.md
│   │   ├── seeed-wio-tracker-l2.md
│   │   ├── seeed-xiao-s3-147.md
│   │   ├── spotpear-esp32-ai-128.md
│   │   ├── viewe-smartring-plus.md
│   │   ├── waveshare-p4-lcd35.md
│   │   ├── waveshare-p4-lcd43.md
│   │   ├── waveshare-s3-185b.md
│   │   ├── waveshare-s3-206.md
│   │   ├── waveshare-s3-216.md
│   │   └── wxm-wg1200.md
│   ├── docs/
│   │   ├── images/
│   │   │   ├── reply-options-simulator.png
│   │   │   ├── swipe-volume-muted-simulator.png
│   │   │   ├── swipe-volume-simulator.png
│   │   │   ├── wifi-portal-confirm.png
│   │   │   ├── wifi-portal-gadget.png
│   │   │   ├── wifi-portal-networks.png
│   │   │   └── wifi-portal-password.png
│   │   ├── power/
│   │   │   ├── km003c.md
│   │   │   ├── ppk2.md
│   │   │   ├── README.md
│   │   │   ├── reterminal-e1002-daily-wake.md
│   │   │   ├── reterminal-e1002-wifi.md
│   │   │   ├── sensecap-watcher-findings.md
│   │   │   ├── sensecap-watcher-profile.csv
│   │   │   ├── sensecap-watcher-sleep-findings.md
│   │   │   ├── sensecap-watcher-sleep-profile.csv
│   │   │   ├── sensecap-watcher.md
│   │   │   ├── usb5v-findings.md
│   │   │   └── usb5v-profile.csv
│   │   ├── appearance.md
│   │   ├── avatar-background.md
│   │   ├── avatar-rendering.md
│   │   ├── avatar-sources.md
│   │   ├── avatar-validation-s3-206.md
│   │   ├── executorch.md
│   │   ├── home-link-network.md
│   │   ├── mirror.md
│   │   ├── pixel-avatars.md
│   │   ├── product-integration.md
│   │   ├── reply-option-selection.md
│   │   ├── software-aec.md
│   │   ├── speaking-animations.md
│   │   └── wifi-portal.md
│   ├── licenses/
│   │   ├── libopus.txt
│   │   ├── libwebp.txt
│   │   ├── LICENSE-noto-sans-sc.txt
│   │   └── montserrat-ofl.txt
│   ├── main/
│   │   ├── boards/
│   │   │   └── olighker-esp32-aio-01-epd420-4c-muse/
│   │   │       ├── board_pins.h
│   │   │       ├── card_font.h
│   │   │       ├── ink.h
│   │   │       ├── ink_table.h
│   │   │       ├── jd79668.c
│   │   │       ├── jd79668.h
│   │   │       └── status.c
│   │   ├── fonts/
│   │   │   ├── epaper_154g_caption_font.h
│   │   │   └── README.md
│   │   ├── llm/
│   │   │   ├── bleu_llm.c
│   │   │   ├── llm_conte.h
│   │   │   ├── llm_poids.h
│   │   │   ├── orbe_apprend.h
│   │   │   ├── orbe_bpe.c
│   │   │   ├── orbe_bpe.h
│   │   │   ├── orbe_bpe_merges.h
│   │   │   ├── orbe_engram.c
│   │   │   ├── orbe_engram.h
│   │   │   ├── orbe_text.c
│   │   │   ├── orbe_text.h
│   │   │   ├── orbe_tokens.h
│   │   │   ├── transformer_step.c
│   │   │   ├── transformer_step.h
│   │   │   └── transformer_vectors.h
│   │   ├── lwip_hooks/
│   │   │   ├── gadget_hooks.h
│   │   │   ├── tcp_resize_guard.h
│   │   │   └── tunnel_napt_guard.h
│   │   ├── adv_pace.h
│   │   ├── aiguilleur.h
│   │   ├── app.c
│   │   ├── app.h
│   │   ├── avatar_cache.c
│   │   ├── avatar_cache.h
│   │   ├── avatar_clip_refs.c
│   │   ├── avatar_clip_refs.h
│   │   ├── avatar_files.c
│   │   ├── avatar_identity.c
│   │   ├── avatar_identity.h
│   │   ├── avatar_motion_console.c
│   │   ├── avatar_motion_console.h
│   │   ├── avatar_request.c
│   │   ├── avatar_request.h
│   │   ├── avatar_sync.c
│   │   ├── avatar_sync.h
│   │   ├── avatar_webp.c
│   │   ├── avatar_webp.h
│   │   ├── ble_basic.c
│   │   ├── ble_basic.h
│   │   ├── ble_central.c
│   │   ├── ble_central.h
│   │   ├── ble_client.c
│   │   ├── ble_coex.c
│   │   ├── ble_coex.h
│   │   ├── ble_commands_task.c
│   │   ├── ble_commands_task.h
│   │   ├── ble_server.c
│   │   ├── ble_server.h
│   │   ├── bleu.c
│   │   ├── bleu_culture.h
│   │   ├── bleu_outils.c
│   │   ├── bleu_outils.h
│   │   ├── bleu_pack.c
│   │   ├── bleu_pack.h
│   │   ├── bug_report.c
│   │   ├── bug_report.h
│   │   ├── button.c
│   │   ├── button.h
│   │   ├── CMakeLists.txt
│   │   ├── config_store.c
│   │   ├── config_store.h
│   │   ├── cult_clins.h
│   │   ├── cult_jokes.h
│   │   ├── culture.h
│   │   ├── daily_wake.c
│   │   ├── daily_wake.h
│   │   ├── daily_wake_core.c
│   │   ├── daily_wake_core.h
│   │   ├── device_key.c
│   │   ├── device_key.h
│   │   ├── diagnostic_log.c
│   │   ├── diagnostic_log.h
│   │   ├── ecoute.c
│   │   ├── ecoute.h
│   │   ├── eg_dialogue.h
│   │   ├── epaper_status.c
│   │   ├── epd_154g.c
│   │   ├── epd_it8951.c
│   │   ├── epd_panel.h
│   │   ├── epd_spectra6.c
│   │   ├── epd_ssd1677.c
│   │   ├── epd_ssd1681.c
│   │   ├── epd_uc8179.c
│   │   ├── error_report.c
│   │   ├── error_report.h
│   │   ├── evergost.c
│   │   ├── evergost.h
│   │   ├── evergost_corpus.h
│   │   ├── evergost_link.inc
│   │   ├── factory_test.c
│   │   ├── factory_test.h
│   │   ├── fast_gcm.c
│   │   ├── fast_gcm.h
│   │   ├── gatt_dbhash.c
│   │   ├── gatt_dbhash.h
│   │   ├── gatt_dbhash_core.c
│   │   ├── gatt_dbhash_core.h
│   │   ├── ghash32.c
│   │   ├── ghash32.h
│   │   ├── guide.md
│   │   ├── helper_task.h
│   │   ├── identity.c
│   │   ├── identity.h
│   │   ├── idf_component.yml
│   │   ├── image_fetch.c
│   │   ├── image_fetch.h
│   │   ├── journal.c
│   │   ├── Kconfig.projbuild
│   │   ├── led_status.c
│   │   ├── led_status.h
│   │   ├── link_events.c
│   │   ├── link_events.h
│   │   ├── link_pairing.c
│   │   ├── link_pairing.h
│   │   ├── link_probe.c
│   │   ├── link_probe.h
│   │   ├── main.c
│   │   ├── matrix_status.c
│   │   ├── mg_face.c
│   │   ├── mg_face.h
│   │   ├── mg_face_core.c
│   │   ├── mg_face_core.h
│   │   ├── mg_face_jpeg.c
│   │   ├── mg_face_jpeg.h
│   │   ├── mg_glue.c
│   │   ├── mg_glue.h
│   │   ├── muse_glue.c
│   │   ├── muse_glue.h
│   │   ├── net_discovery.c
│   │   ├── net_discovery.h
│   │   ├── noise_control.cpp
│   │   ├── noise_control.h
│   │   ├── noise_tunnel.cpp
│   │   ├── noise_tunnel.h
│   │   ├── noise_tunnel_internal.h
│   │   ├── noise_upgrade.h
│   │   ├── notes.c
│   │   ├── ota.c
│   │   ├── ota.h
│   │   ├── owner_data.c
│   │   ├── owner_data.h
│   │   ├── pair_confirm_console.c
│   │   ├── pair_confirm_console.h
│   │   ├── pairing_signer_policy.c
│   │   ├── pairing_signer_policy.h
│   │   ├── pairing_transcript.c
│   │   ├── pairing_transcript.h
│   │   ├── persona.h
│   │   ├── pipeline_bench.cpp
│   │   ├── pixel_avatar.c
│   │   ├── pixel_font.c
│   │   ├── pixel_font.h
│   │   ├── portal_server.c
│   │   ├── portal_server.h
│   │   ├── portal_wire.c
│   │   ├── portal_wire.h
│   │   ├── refs_annees.h
│   │   ├── register_family.h
│   │   ├── repertoire.h
│   │   ├── reset_reason.h
│   │   ├── resetup_gap.h
│   │   ├── reterminal_battery.c
│   │   ├── reterminal_battery.h
│   │   ├── reterminal_sht4x.c
│   │   ├── reterminal_sht4x.h
│   │   ├── savoir.h
│   │   ├── sdk_token_console.c
│   │   ├── sdk_token_console.h
│   │   ├── sensecap_sensors.c
│   │   ├── sensecap_sensors.h
│   │   ├── session_image.c
│   │   ├── session_image.h
│   │   ├── session_image_core.c
│   │   ├── session_image_core.h
│   │   ├── setup_boot.h
│   │   ├── sound_play.c
│   │   ├── sound_play.h
│   │   ├── stack_monitor.c
│   │   ├── stack_monitor.h
│   │   ├── token_fp.c
│   │   ├── token_fp.h
│   │   ├── tunnel_netif.c
│   │   ├── tunnel_netif.h
│   │   ├── tunnel_relay.c
│   │   ├── tunnel_relay.h
│   │   ├── uc8179_gray4_lut.h
│   │   ├── vm_api.c
│   │   ├── vm_api.h
│   │   ├── vm_connect.h
│   │   ├── vm_file_path.h
│   │   ├── voice.c
│   │   ├── voice.h
│   │   ├── voice_board.c
│   │   ├── voice_board.h
│   │   ├── voice_board_respeaker_lite.c
│   │   ├── voice_board_satellite1.c
│   │   ├── voice_board_select.cmake
│   │   ├── voice_board_waveshare_154g.c
│   │   ├── voice_board_xvf3800.c
│   │   ├── voice_muse_chat.c
│   │   ├── voice_muse_chat.h
│   │   ├── voice_player.c
│   │   ├── voice_player.h
│   │   ├── voix.c
│   │   ├── voix.h
│   │   ├── wake_word.c
│   │   ├── wake_word.h
│   │   ├── waveshare_154g_shtc3.c
│   │   ├── waveshare_154g_shtc3.h
│   │   ├── wifi_known.c
│   │   ├── wifi_known.h
│   │   ├── wifi_known_auth.h
│   │   ├── wifi_mgr.c
│   │   ├── wifi_mgr.h
│   │   ├── wifi_portal.c
│   │   ├── wifi_portal.html
│   │   ├── ws_mask.h
│   │   ├── xvf3800.c
│   │   └── xvf3800.h
│   ├── simulator/
│   │   ├── compat/
│   │   │   ├── driver/
│   │   │   │   └── gpio.h
│   │   │   ├── freertos/
│   │   │   │   ├── event_groups.h
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── queue.h
│   │   │   │   └── semphr.h
│   │   │   ├── mbedtls/
│   │   │   │   └── base64.h
│   │   │   ├── cJSON.h
│   │   │   ├── esp_app_desc.h
│   │   │   ├── esp_codec_dev.h
│   │   │   ├── esp_err.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_mac.h
│   │   │   ├── esp_system.h
│   │   │   ├── esp_timer.h
│   │   │   ├── muse_restart.h
│   │   │   ├── sdkconfig.h
│   │   │   ├── sim_platform.h
│   │   │   └── string.h
│   │   ├── include/
│   │   │   ├── mbedtls/
│   │   │   │   └── platform_util.h
│   │   │   └── sim_board.h
│   │   ├── src/
│   │   │   ├── main.c
│   │   │   ├── sim_board.c
│   │   │   ├── sim_haptics.c
│   │   │   ├── sim_passcode.c
│   │   │   ├── sim_platform.c
│   │   │   ├── sim_services.c
│   │   │   ├── sim_services.h
│   │   │   └── sim_stubs.c
│   │   ├── tests/
│   │   │   ├── apps_lvgl_fakes/
│   │   │   │   ├── cJSON.h
│   │   │   │   └── wasm_export.h
│   │   │   ├── apps_ui_fakes/
│   │   │   │   └── esp_pthread.h
│   │   │   ├── confirm_fakes/
│   │   │   │   ├── mg_ble.h
│   │   │   │   ├── mg_voice.h
│   │   │   │   ├── muse_local_press.h
│   │   │   │   └── muse_video.h
│   │   │   ├── scenarios/
│   │   │   │   ├── call-speaker-false.txt
│   │   │   │   ├── call-speaker-true.txt
│   │   │   │   ├── error.txt
│   │   │   │   ├── idle.txt
│   │   │   │   ├── listening.txt
│   │   │   │   ├── options.txt
│   │   │   │   ├── pairing.txt
│   │   │   │   ├── sound.txt
│   │   │   │   └── thinking.txt
│   │   │   ├── settings_fakes/
│   │   │   │   └── esp_mac.h
│   │   │   ├── apps_lvgl_harness.c
│   │   │   ├── apps_ui_text_harness.c
│   │   │   ├── avatar_canvas_harness.c
│   │   │   ├── avatar_motion_ui_harness.c
│   │   │   ├── avatar_theme_ui_harness.c
│   │   │   ├── avatar_ui_harness.c
│   │   │   ├── caption_layout_harness.c
│   │   │   ├── confirm_disc_harness.c
│   │   │   ├── draw_buf_harness.c
│   │   │   ├── image_transform_harness.c
│   │   │   ├── latest_reply_harness.c
│   │   │   ├── menu_layout_harness.c
│   │   │   ├── muse_ring_clip_harness.c
│   │   │   ├── options_ui_harness.c
│   │   │   ├── rim_hints_harness.c
│   │   │   ├── settings_text_harness.c
│   │   │   ├── status_label_harness.c
│   │   │   ├── test_simulator.py
│   │   │   ├── theme_ui_harness.c
│   │   │   └── volume_swipe_harness.c
│   │   ├── .gitignore
│   │   ├── avatar_theme_tests.cmake
│   │   ├── CMakeLists.txt
│   │   ├── lv_conf.h
│   │   ├── README.md
│   │   ├── render_screens.sh
│   │   └── THIRD_PARTY.md
│   ├── tests/
│   │   ├── app_store_fakes/
│   │   │   ├── mbedtls/
│   │   │   │   └── md.h
│   │   │   ├── esp_attr.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   └── stat_fault.h
│   │   ├── attestation_worker_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── idf_additions.h
│   │   │   │   ├── semphr.h
│   │   │   │   ├── task.h
│   │   │   │   └── timers.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   └── esp_timer.h
│   │   ├── avatar_webp/
│   │   │   ├── fixtures/
│   │   │   │   ├── alpha.webp
│   │   │   │   ├── animated.webp
│   │   │   │   ├── gradient1600.webp
│   │   │   │   └── red.webp
│   │   │   ├── CMakeLists.txt
│   │   │   └── harness.c
│   │   ├── battery_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   └── semphr.h
│   │   │   ├── esp_attr.h
│   │   │   ├── esp_err.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_pm.h
│   │   │   ├── esp_system.h
│   │   │   ├── esp_timer.h
│   │   │   ├── nvs.h
│   │   │   └── sdkconfig.h
│   │   ├── ble_client_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   └── semphr.h
│   │   │   ├── host/
│   │   │   │   ├── ble_gap.h
│   │   │   │   ├── ble_gatt.h
│   │   │   │   ├── ble_hs.h
│   │   │   │   ├── ble_hs_adv.h
│   │   │   │   ├── ble_hs_mbuf.h
│   │   │   │   └── ble_uuid.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_timer.h
│   │   │   ├── nimble_fake.h
│   │   │   └── sdkconfig.h
│   │   ├── ble_coex_fakes/
│   │   │   ├── freertos/
│   │   │   │   └── FreeRTOS.h
│   │   │   ├── private/
│   │   │   │   └── esp_coexist_internal.h
│   │   │   ├── esp_attr.h
│   │   │   ├── esp_idf_version.h
│   │   │   ├── esp_log.h
│   │   │   └── sdkconfig.h
│   │   ├── face_fakes/
│   │   │   ├── rom/
│   │   │   │   └── tjpgd.h
│   │   │   └── tjpgd_libjpeg.c
│   │   ├── face_vectors/
│   │   │   ├── synthetic_233.jpg
│   │   │   ├── synthetic_480.jpg
│   │   │   ├── synthetic_480_progressive.jpg
│   │   │   ├── synthetic_64.png
│   │   │   └── synthetic_64.webp
│   │   ├── fast_gcm_fakes/
│   │   │   ├── aes/
│   │   │   │   ├── esp_aes.h
│   │   │   │   └── esp_aes_gcm.h
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   └── semphr.h
│   │   │   ├── mbedtls/
│   │   │   │   └── platform_util.h
│   │   │   ├── psa/
│   │   │   │   └── crypto.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_memory_utils.h
│   │   │   ├── fast_gcm_fake.h
│   │   │   └── sdkconfig.h
│   │   ├── helper_task_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── idf_additions.h
│   │   │   │   ├── task.h
│   │   │   │   └── timers.h
│   │   │   └── esp_heap_caps.h
│   │   ├── identity_fakes/
│   │   │   └── esp_mac.h
│   │   ├── image_fetch_fakes/
│   │   │   ├── rom/
│   │   │   │   └── tjpgd.h
│   │   │   ├── esp_err.h
│   │   │   ├── esp_http_client.h
│   │   │   ├── esp_timer.h
│   │   │   ├── image_fetch_alloc.h
│   │   │   └── sdkconfig.h
│   │   ├── lcd_bands_fakes/
│   │   │   ├── driver/
│   │   │   │   └── gpio.h
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── queue.h
│   │   │   │   ├── semphr.h
│   │   │   │   └── task.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_lcd_panel_io.h
│   │   │   ├── esp_lcd_panel_ops.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_lv_adapter.h
│   │   │   ├── esp_rom_sys.h
│   │   │   ├── esp_timer.h
│   │   │   ├── lcd_bands_fakes.h
│   │   │   ├── muse_mem.h
│   │   │   ├── muse_mic_ring.h
│   │   │   ├── muse_turn_dot.h
│   │   │   └── muse_video.h
│   │   ├── link_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── queue.h
│   │   │   │   ├── semphr.h
│   │   │   │   └── task.h
│   │   │   ├── lwip/
│   │   │   │   ├── ip4_addr.h
│   │   │   │   └── sockets.h
│   │   │   ├── mbedtls/
│   │   │   │   └── base64.h
│   │   │   ├── bootloader_common.h
│   │   │   ├── cJSON.c
│   │   │   ├── cJSON.h
│   │   │   ├── esp_app_desc.h
│   │   │   ├── esp_crt_bundle.h
│   │   │   ├── esp_efuse.h
│   │   │   ├── esp_efuse_table.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_http_client.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_log_write.h
│   │   │   ├── esp_netif.h
│   │   │   ├── esp_ota_ops.h
│   │   │   ├── esp_partition.h
│   │   │   ├── esp_random.h
│   │   │   ├── esp_system.h
│   │   │   ├── esp_timer.h
│   │   │   ├── esp_tls.h
│   │   │   ├── esp_wifi.h
│   │   │   ├── muse_restart.h
│   │   │   ├── network_proxy.h
│   │   │   ├── network_proxy_tls.h
│   │   │   ├── nvs.h
│   │   │   ├── nvs_flash.h
│   │   │   └── stack_monitor.c
│   │   ├── lwip_host/
│   │   │   ├── arch/
│   │   │   │   ├── cc.h
│   │   │   │   └── sys_arch.h
│   │   │   └── lwipopts.h
│   │   ├── muse_aec_fakes/
│   │   │   ├── esp_aec.h
│   │   │   ├── esp_err.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   └── sdkconfig.h
│   │   ├── muse_image_id_v1/
│   │   │   ├── muse_image_id.c
│   │   │   └── muse_image_id.h
│   │   ├── pairing_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   └── semphr.h
│   │   │   ├── esp_efuse.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_random.h
│   │   │   ├── esp_timer.h
│   │   │   ├── psa_crypto_driver_esp_ecdsa.h
│   │   │   └── psa_crypto_driver_esp_ecdsa_contexts.h
│   │   ├── pmu_fakes/
│   │   │   ├── driver/
│   │   │   │   └── i2c_master.h
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   └── task.h
│   │   │   ├── esp_check.h
│   │   │   ├── esp_err.h
│   │   │   └── esp_log.h
│   │   ├── power_test_fakes/
│   │   │   └── esp_err.h
│   │   ├── proxy_fakes/
│   │   │   ├── freertos/
│   │   │   │   └── FreeRTOS.h
│   │   │   ├── esp_crt_bundle.h
│   │   │   ├── esp_timer.h
│   │   │   ├── esp_tls.h
│   │   │   └── esp_transport.h
│   │   ├── secure_random_fakes/
│   │   │   ├── host/
│   │   │   │   ├── esp_log.h
│   │   │   │   ├── esp_random.h
│   │   │   │   └── sdkconfig.h
│   │   │   ├── esp_bt.h
│   │   │   └── esp_wifi.h
│   │   ├── smp_esp_fakes/
│   │   │   ├── esp_app_desc.h
│   │   │   ├── esp_bootloader_desc.h
│   │   │   ├── esp_err.h
│   │   │   ├── esp_image_format.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_ota_ops.h
│   │   │   ├── esp_partition.h
│   │   │   ├── nvs.h
│   │   │   └── sdkconfig.h
│   │   ├── sound_play_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── idf_additions.h
│   │   │   │   └── queue.h
│   │   │   ├── sdkconfig.h
│   │   │   └── sound_play_alloc.h
│   │   ├── vectors/
│   │   │   ├── esp_lvgl_adapter/
│   │   │   │   ├── pause_0.6.4.c
│   │   │   │   └── touch_read_0.6.4.c
│   │   │   ├── h264/
│   │   │   │   ├── regress/
│   │   │   │   │   ├── carry_cut.au
│   │   │   │   │   ├── crash_plain_resume_oob.au
│   │   │   │   │   ├── fngap.au
│   │   │   │   │   ├── ps_only.au
│   │   │   │   │   ├── README.md
│   │   │   │   │   ├── sei_aud_only.au
│   │   │   │   │   ├── ub_sps_crop_overflow_h.au
│   │   │   │   │   ├── ub_sps_crop_overflow_i32.au
│   │   │   │   │   ├── ub_sps_crop_overflow_w.au
│   │   │   │   │   ├── ub_sps_dpb_div0.au
│   │   │   │   │   └── ub_vlc_shift_overflow.au
│   │   │   │   ├── syn_off.264
│   │   │   │   ├── syn_on.264
│   │   │   │   ├── syn_ref2.264
│   │   │   │   ├── testsrc2_208.264
│   │   │   │   ├── ui_clock_466.264
│   │   │   │   ├── ui_edit_466.264
│   │   │   │   ├── vt_112_crop.264
│   │   │   │   └── vt_80_crop.264
│   │   │   ├── lvgl/
│   │   │   │   ├── display_9.6.0.c
│   │   │   │   ├── draw_buf_9.6.0.c
│   │   │   │   ├── image_area_9.6.0.c
│   │   │   │   ├── snapshot_9.6.0.c
│   │   │   │   └── transform_rows_9.6.0.c
│   │   │   ├── vp8/
│   │   │   │   ├── make_vectors.py
│   │   │   │   ├── md5.txt
│   │   │   │   ├── p0_altref.ivf
│   │   │   │   ├── p0_keyframes.ivf
│   │   │   │   ├── p0_rt_normallf.ivf
│   │   │   │   ├── p1_good.ivf
│   │   │   │   ├── p1_static.ivf
│   │   │   │   ├── p2_4parts_er.ivf
│   │   │   │   └── p3_fullpel.ivf
│   │   │   ├── device_handshake_transcript_v1.json
│   │   │   ├── device_key_known_answer.json
│   │   │   ├── gatt_dbhash_emo1.txt
│   │   │   └── link_pairing_v5.json
│   │   ├── video_fill_fakes/
│   │   │   ├── driver/
│   │   │   │   └── gpio.h
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── queue.h
│   │   │   │   ├── semphr.h
│   │   │   │   └── task.h
│   │   │   ├── esp_attr.h
│   │   │   ├── esp_codec_dev.h
│   │   │   ├── esp_debug_helpers.h
│   │   │   ├── esp_err.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_system.h
│   │   │   ├── esp_timer.h
│   │   │   ├── lvgl.h
│   │   │   └── sdkconfig.h
│   │   ├── video_seams_fakes/
│   │   │   ├── esp_attr.h
│   │   │   └── sdkconfig.h
│   │   ├── video_slots/
│   │   │   ├── fake/
│   │   │   │   ├── freertos/
│   │   │   │   │   ├── FreeRTOS.h
│   │   │   │   │   ├── queue.h
│   │   │   │   │   ├── semphr.h
│   │   │   │   │   └── task.h
│   │   │   │   ├── esp_debug_helpers.h
│   │   │   │   ├── esp_heap_caps.h
│   │   │   │   ├── esp_log.h
│   │   │   │   ├── esp_lv_adapter.h
│   │   │   │   ├── esp_rom_md5.h
│   │   │   │   ├── esp_system.h
│   │   │   │   ├── esp_timer.h
│   │   │   │   ├── fake_rtos.h
│   │   │   │   ├── lvgl.h
│   │   │   │   ├── muse_board.h
│   │   │   │   ├── muse_restart.h
│   │   │   │   └── sdkconfig.h
│   │   │   └── harness.c
│   │   ├── voice_call_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── idf_additions.h
│   │   │   │   ├── queue.h
│   │   │   │   ├── stream_buffer.h
│   │   │   │   └── task.h
│   │   │   ├── session/
│   │   │   │   ├── freertos/
│   │   │   │   │   └── task.h
│   │   │   │   └── esp_err.h
│   │   │   ├── voice_pe/
│   │   │   │   ├── freertos/
│   │   │   │   │   ├── idf_additions.h
│   │   │   │   │   └── task.h
│   │   │   │   ├── esp_err.h
│   │   │   │   └── sdkconfig.h
│   │   │   ├── wake/
│   │   │   │   ├── esp_app_desc.h
│   │   │   │   └── nvs.h
│   │   │   ├── esp_attr.h
│   │   │   ├── esp_heap_caps.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_random.h
│   │   │   ├── esp_timer.h
│   │   │   ├── sdkconfig.h
│   │   │   └── wall_clock.h
│   │   ├── wifi_mgr_fakes/
│   │   │   ├── freertos/
│   │   │   │   ├── event_groups.h
│   │   │   │   ├── FreeRTOS.h
│   │   │   │   ├── semphr.h
│   │   │   │   ├── task.h
│   │   │   │   └── timers.h
│   │   │   ├── soc/
│   │   │   │   └── soc_caps.h
│   │   │   ├── esp_event.h
│   │   │   ├── esp_log.h
│   │   │   ├── esp_netif.h
│   │   │   ├── esp_timer.h
│   │   │   ├── esp_wifi.h
│   │   │   ├── network_proxy_tls.h
│   │   │   └── wifi_mgr_fakes.h
│   │   ├── app_files_harness.c
│   │   ├── app_store_harness.c
│   │   ├── apps_vm_chat_harness.c
│   │   ├── avatar_model_harness.c
│   │   ├── avatar_render_harness.c
│   │   ├── avatar_request_harness.c
│   │   ├── avatar_settings_harness.c
│   │   ├── avatar_theme_settings_harness.c
│   │   ├── ble_client_harness.c
│   │   ├── ble_coex_harness.c
│   │   ├── ble_commands_harness.c
│   │   ├── ble_ota_harness.c
│   │   ├── ble_server_harness.c
│   │   ├── camera_harness.c
│   │   ├── CORE.txt
│   │   ├── daily_wake_harness.c
│   │   ├── device_key_harness.c
│   │   ├── epd_154g_rotation_harness.c
│   │   ├── fast_gcm_harness.c
│   │   ├── gadget_clear_harness.c
│   │   ├── gadget_transport_harness.cpp
│   │   ├── gatt_dbhash_harness.c
│   │   ├── generic_power_test_harness.c
│   │   ├── generic_power_test_stub.h
│   │   ├── ghash32_harness.c
│   │   ├── h264_regress_harness.c
│   │   ├── helper_task_harness.c
│   │   ├── host_child.py
│   │   ├── host_cjson.c
│   │   ├── host_cjson.py
│   │   ├── host_compat.h
│   │   ├── host_crypto.py
│   │   ├── host_freeink.py
│   │   ├── host_opus.py
│   │   ├── host_sanitizers.py
│   │   ├── iris_power_test_harness.c
│   │   ├── lc3_interop_tool.c
│   │   ├── lc3_rates_harness.c
│   │   ├── lcd_bands_harness.c
│   │   ├── libvpx_vp8_harness.c
│   │   ├── libvpx_vp8_threads_harness.c
│   │   ├── link_bug_report_harness.c
│   │   ├── link_config_store_harness.c
│   │   ├── link_control_stream_end_harness.cpp
│   │   ├── link_control_stream_harness.cpp
│   │   ├── link_daemon_requests_harness.cpp
│   │   ├── link_diagnostic_log_harness.c
│   │   ├── link_discover_task_harness.c
│   │   ├── link_discovery_harness.c
│   │   ├── link_discovery_payload_checks.h
│   │   ├── link_discovery_payload_harness.cpp
│   │   ├── link_epaper_status_harness.c
│   │   ├── link_error_report_harness.c
│   │   ├── link_events_harness.c
│   │   ├── link_identity_harness.c
│   │   ├── link_image_fetch_harness.c
│   │   ├── link_node_id_harness.c
│   │   ├── link_noise_control_test_support.h
│   │   ├── link_noise_session_harness.c
│   │   ├── link_noise_transport_harness.cpp
│   │   ├── link_noise_tunnel_harness.cpp
│   │   ├── link_noise_upgrade_harness.c
│   │   ├── link_ota_harness.c
│   │   ├── link_pairing_handshake_harness.c
│   │   ├── link_pairing_signer_policy_harness.c
│   │   ├── link_pairing_transcript_harness.c
│   │   ├── link_reprovision_journal_harness.c
│   │   ├── link_reterminal_sht4x_harness.c
│   │   ├── link_sensecap_sensors_harness.c
│   │   ├── link_sound_play_harness.c
│   │   ├── link_sticky_ssd2677_harness.c
│   │   ├── link_tls_resume_harness.cpp
│   │   ├── link_token_pair_lock_harness.c
│   │   ├── link_token_refusal_harness.c
│   │   ├── link_vm_api_harness.c
│   │   ├── link_vm_connect_harness.c
│   │   ├── link_waveshare_154g_page_harness.c
│   │   ├── link_waveshare_154g_page_policy_harness.c
│   │   ├── link_waveshare_154g_shtc3_driver_harness.c
│   │   ├── link_waveshare_154g_shtc3_harness.c
│   │   ├── link_wifi_known_harness.c
│   │   ├── log_tee_harness.c
│   │   ├── lwip_tcp_options_harness.c
│   │   ├── mg_codec_harness.c
│   │   ├── mg_fake_gadget.c
│   │   ├── mg_hand_token_glue.c
│   │   ├── mg_hand_token_owner_harness.c
│   │   ├── mg_haptic_test_harness.c
│   │   ├── mg_link_answer_harness.c
│   │   ├── mg_opus_interop.c
│   │   ├── mg_play_harness.c
│   │   ├── mg_proto_harness.c
│   │   ├── mg_session_gadget_ble.c
│   │   ├── mg_session_gadget_ble.h
│   │   ├── mg_session_gadget_harness.cpp
│   │   ├── mg_session_harness.c
│   │   ├── mg_settings_asan_harness.c
│   │   ├── mg_smp_esp_server.c
│   │   ├── mg_token_proof_ref.c
│   │   ├── mg_ui_harness.c
│   │   ├── mg_unlock_harness.c
│   │   ├── mosaico_camera_fakes.h
│   │   ├── mosaico_camera_harness.c
│   │   ├── motion_cycle_capture.csv
│   │   ├── motion_harness.c
│   │   ├── motion_landing_capture.csv
│   │   ├── motion_lowering_capture.csv
│   │   ├── motion_pickup_capture.csv
│   │   ├── motion_putdown_capture.csv
│   │   ├── muse_adpcm_harness.c
│   │   ├── muse_aec_harness.c
│   │   ├── muse_audio_tx_harness.c
│   │   ├── muse_battery_harness.c
│   │   ├── muse_bootguard_nvs_harness.c
│   │   ├── muse_call_register_harness.c
│   │   ├── muse_call_register_session_harness.cpp
│   │   ├── muse_eink_harness.cpp
│   │   ├── muse_eink_navigation_harness.cpp
│   │   ├── muse_eink_refresh_harness.cpp
│   │   ├── muse_eink_text_harness.cpp
│   │   ├── muse_eink_wifi_harness.cpp
│   │   ├── muse_mirror_audio_harness.c
│   │   ├── muse_mirror_harness.c
│   │   ├── muse_mirror_iris_harness.c
│   │   ├── muse_mirror_serial_harness.c
│   │   ├── muse_mirror_session_harness.c
│   │   ├── muse_mirror_text_harness.c
│   │   ├── muse_mirror_text_lvgl_harness.c
│   │   ├── muse_mirror_text_queue_harness.c
│   │   ├── muse_options_harness.c
│   │   ├── muse_passcode_harness.c
│   │   ├── muse_photo_note_harness.c
│   │   ├── muse_pixel_perf_harness.c
│   │   ├── muse_pixel_perf_reference.c
│   │   ├── muse_pmu_harness.c
│   │   ├── muse_ptt_frame_harness.c
│   │   ├── muse_ptt_handsfree_hook.c
│   │   ├── muse_ptt_input_harness.c
│   │   ├── muse_ptt_settings_harness.c
│   │   ├── muse_ptt_ui_fakes.h
│   │   ├── muse_ptt_voice_harness.c
│   │   ├── muse_serial_chat_harness.c
│   │   ├── muse_server_host_settings_harness.c
│   │   ├── muse_settings_reset_harness.c
│   │   ├── muse_spk_barge_harness.c
│   │   ├── muse_spk_dsp_harness.c
│   │   ├── muse_subs_harness.c
│   │   ├── muse_subs_tall_harness.c
│   │   ├── muse_vdirty_h264_harness.c
│   │   ├── muse_video_fit_harness.c
│   │   ├── muse_video_harness.c
│   │   ├── muse_voice_call_core_harness.c
│   │   ├── muse_voice_call_harness.cpp
│   │   ├── muse_voice_note_harness.c
│   │   ├── muse_wakeword_harness.c
│   │   ├── musegadgetstest_vp8_loop_harness.c
│   │   ├── musegadgetstest_x264_loop_harness.c
│   │   ├── network_proxy_tls_harness.c
│   │   ├── noise_core_harness.cpp
│   │   ├── noise_core_inplace_harness.cpp
│   │   ├── noise_device_key_attestation_worker_harness.cpp
│   │   ├── noise_device_key_handshake_harness.cpp
│   │   ├── noise_session_inplace_harness.cpp
│   │   ├── noise_xx_vector_harness.cpp
│   │   ├── OPTIN.txt
│   │   ├── owner_data_fakes.h
│   │   ├── owner_data_harness.c
│   │   ├── owner_reset_harness.c
│   │   ├── p4_csi_camera_fakes.h
│   │   ├── p4_csi_camera_harness.c
│   │   ├── picture_decoders_harness.c
│   │   ├── pixel_test_sanitizers.py
│   │   ├── portal_fixture.c
│   │   ├── portal_frame_fixture.c
│   │   ├── portal_join_fixture.c
│   │   ├── portal_keeper_fixture.c
│   │   ├── portal_timer_fixture.c
│   │   ├── power_test_board_harness.c
│   │   ├── power_test_bsp_harness.c
│   │   ├── power_test_fixture.py
│   │   ├── power_test_harness.c
│   │   ├── product_hooks_harness.cpp
│   │   ├── rotation_settings_harness.c
│   │   ├── secure_random_harness.c
│   │   ├── secure_random_noise_harness.cpp
│   │   ├── sscma_proto_harness.c
│   │   ├── sticky_power_test_display_harness.cpp
│   │   ├── sticky_power_test_harness.c
│   │   ├── subs_vectors_harness.c
│   │   ├── test_app_api.py
│   │   ├── test_app_files.py
│   │   ├── test_app_py_names.py
│   │   ├── test_app_store.py
│   │   ├── test_apps_capabilities.py
│   │   ├── test_apps_dev.py
│   │   ├── test_apps_lvgl.py
│   │   ├── test_apps_ui.py
│   │   ├── test_apps_vm.py
│   │   ├── test_as_if_battery.py
│   │   ├── test_atk_dnesp32s3_box2.py
│   │   ├── test_av60.py
│   │   ├── test_avatar_animation_targets.py
│   │   ├── test_avatar_background.py
│   │   ├── test_avatar_budget.py
│   │   ├── test_avatar_clips.py
│   │   ├── test_avatar_context.py
│   │   ├── test_avatar_install.py
│   │   ├── test_avatar_matte.py
│   │   ├── test_avatar_matte_conformance.py
│   │   ├── test_avatar_model.py
│   │   ├── test_avatar_motion_runtime.py
│   │   ├── test_avatar_render.py
│   │   ├── test_avatar_request.py
│   │   ├── test_avatar_save_retry.py
│   │   ├── test_avatar_settings.py
│   │   ├── test_avatar_theme_settings.py
│   │   ├── test_bench_dump_and_safe.py
│   │   ├── test_ble_client.py
│   │   ├── test_ble_coex.py
│   │   ├── test_ble_commands.py
│   │   ├── test_ble_gadget_boards.py
│   │   ├── test_ble_ota.py
│   │   ├── test_ble_server.py
│   │   ├── test_ble_setup_page.py
│   │   ├── test_bmi270_device.py
│   │   ├── test_board_sh_logs.py
│   │   ├── test_box3_microphone.py
│   │   ├── test_buffer_bounds.py
│   │   ├── test_call_owner_reads.py
│   │   ├── test_calling_avatar.py
│   │   ├── test_camera.py
│   │   ├── test_cardputer_navigation.py
│   │   ├── test_cardputer_v11.py
│   │   ├── test_cjk_noto_font_source.py
│   │   ├── test_cjson_print_free.py
│   │   ├── test_coexist_bench.py
│   │   ├── test_core2_buttons.py
│   │   ├── test_corematrix.py
│   │   ├── test_daily_wake.py
│   │   ├── test_deotaland_rorolee.py
│   │   ├── test_device_auth_contract.py
│   │   ├── test_device_key.py
│   │   ├── test_dfrobot_unihiker_k10.py
│   │   ├── test_dma_reserve_config.py
│   │   ├── test_epd_154g_rotation.py
│   │   ├── test_factory_test_access.py
│   │   ├── test_flash_backup.py
│   │   ├── test_flash_safety.py
│   │   ├── test_gadget_clear.py
│   │   ├── test_gadget_fail_closed.py
│   │   ├── test_gadget_transport.py
│   │   ├── test_gatt_dbhash.py
│   │   ├── test_generic_power_test.py
│   │   ├── test_ghash32.py
│   │   ├── test_home_bt_icon.py
│   │   ├── test_host_crypto.py
│   │   ├── test_host_sanitizers.py
│   │   ├── test_iris_power_console.py
│   │   ├── test_km003c_ptest.py
│   │   ├── test_lcd_band_wait.py
│   │   ├── test_lcd_bands_recovery.py
│   │   ├── test_lcd_tearing_effect.py
│   │   ├── test_libvpx_vp8.py
│   │   ├── test_link_ble_lifecycle_contract.py
│   │   ├── test_link_bug_report.py
│   │   ├── test_link_config_store.py
│   │   ├── test_link_control_stream.py
│   │   ├── test_link_daemon_requests.py
│   │   ├── test_link_device_description.py
│   │   ├── test_link_diagnostic_log.py
│   │   ├── test_link_discovery.py
│   │   ├── test_link_encrypted_pairing_contract.py
│   │   ├── test_link_endpoint_lifecycle.py
│   │   ├── test_link_epaper_status.py
│   │   ├── test_link_error_report.py
│   │   ├── test_link_events.py
│   │   ├── test_link_gadget_setup.py
│   │   ├── test_link_helper_task_contract.py
│   │   ├── test_link_identity.py
│   │   ├── test_link_image_fetch.py
│   │   ├── test_link_node_id.py
│   │   ├── test_link_noise_session.py
│   │   ├── test_link_noise_tunnel.py
│   │   ├── test_link_oled_status.py
│   │   ├── test_link_open_wifi_setup.py
│   │   ├── test_link_ota.py
│   │   ├── test_link_owner_change_session.py
│   │   ├── test_link_pairing_handshake.py
│   │   ├── test_link_pairing_signer_policy.py
│   │   ├── test_link_pairing_transcript.py
│   │   ├── test_link_raw_tunnel.py
│   │   ├── test_link_reset_forgets_pairings.py
│   │   ├── test_link_reterminal_sht4x.py
│   │   ├── test_link_sensecap_sensors.py
│   │   ├── test_link_server_hosts.py
│   │   ├── test_link_setup_failure_servers.py
│   │   ├── test_link_sound_play.py
│   │   ├── test_link_spi_display_backends.py
│   │   ├── test_link_sticky_ssd2677.py
│   │   ├── test_link_tls_resume.py
│   │   ├── test_link_token_refusal.py
│   │   ├── test_link_transport_contract.py
│   │   ├── test_link_unpair_storage_contract.py
│   │   ├── test_link_vm_api.py
│   │   ├── test_link_vm_auth_token_contract.py
│   │   ├── test_link_waveshare_154g_audio.py
│   │   ├── test_link_waveshare_154g_page.py
│   │   ├── test_link_waveshare_154g_shtc3.py
│   │   ├── test_link_wg1200_commands.py
│   │   ├── test_link_wifi_known.py
│   │   ├── test_link_wifi_rejoin.py
│   │   ├── test_local_press.py
│   │   ├── test_log_tee.py
│   │   ├── test_lv_mem_floor.py
│   │   ├── test_lvgl_adapter_fix.py
│   │   ├── test_lvgl_adapter_touch_fix.py
│   │   ├── test_lvgl_component.py
│   │   ├── test_lvgl_draw_buf_fix.py
│   │   ├── test_lvgl_transform_fix.py
│   │   ├── test_lwip_tcp_options.py
│   │   ├── test_mbedtls_bundle_config.py
│   │   ├── test_mg_att_confirm.py
│   │   ├── test_mg_bench_input.py
│   │   ├── test_mg_ble.py
│   │   ├── test_mg_ble_client.py
│   │   ├── test_mg_codecs.py
│   │   ├── test_mg_confirm.py
│   │   ├── test_mg_face.py
│   │   ├── test_mg_hand_token_owner.py
│   │   ├── test_mg_haptic_test.py
│   │   ├── test_mg_haptics_core.py
│   │   ├── test_mg_link_answer.py
│   │   ├── test_mg_linkpol.py
│   │   ├── test_mg_play.py
│   │   ├── test_mg_session.py
│   │   ├── test_mg_session_seal.py
│   │   ├── test_mg_smp.py
│   │   ├── test_mg_speaker_reports.py
│   │   ├── test_mg_token_proof.py
│   │   ├── test_mg_ui.py
│   │   ├── test_mg_unlock.py
│   │   ├── test_minimal_profile.py
│   │   ├── test_minimp3.py
│   │   ├── test_mosaico_camera.py
│   │   ├── test_motion.py
│   │   ├── test_muse_adpcm.py
│   │   ├── test_muse_aec.py
│   │   ├── test_muse_audio_dma.py
│   │   ├── test_muse_audio_read_mic.py
│   │   ├── test_muse_audio_tx.py
│   │   ├── test_muse_battery.py
│   │   ├── test_muse_bench_dumps.py
│   │   ├── test_muse_ble_gate.py
│   │   ├── test_muse_ble_wifi_join.py
│   │   ├── test_muse_bootguard.py
│   │   ├── test_muse_brightness_floor.py
│   │   ├── test_muse_c6_flush.py
│   │   ├── test_muse_call_at.py
│   │   ├── test_muse_call_backstop.py
│   │   ├── test_muse_call_layout.py
│   │   ├── test_muse_call_lock.py
│   │   ├── test_muse_call_register.py
│   │   ├── test_muse_call_register_session.py
│   │   ├── test_muse_call_rrect.py
│   │   ├── test_muse_call_stats.py
│   │   ├── test_muse_call_video_met.py
│   │   ├── test_muse_caption_hint.py
│   │   ├── test_muse_caption_wrap.py
│   │   ├── test_muse_charge_dark.py
│   │   ├── test_muse_chat_device_auth.py
│   │   ├── test_muse_chat_json_hooks.py
│   │   ├── test_muse_chat_link_errors.py
│   │   ├── test_muse_chat_link_note.py
│   │   ├── test_muse_chat_liveness.py
│   │   ├── test_muse_chat_session.py
│   │   ├── test_muse_chat_upgrade.py
│   │   ├── test_muse_component_sources.py
│   │   ├── test_muse_console_install.py
│   │   ├── test_muse_console_write.py
│   │   ├── test_muse_dictation.py
│   │   ├── test_muse_eink.py
│   │   ├── test_muse_eink_navigation.py
│   │   ├── test_muse_eink_presentation.py
│   │   ├── test_muse_eink_refresh.py
│   │   ├── test_muse_emoji.py
│   │   ├── test_muse_full_reply.py
│   │   ├── test_muse_image_id.py
│   │   ├── test_muse_lang.py
│   │   ├── test_muse_markdown_captions.py
│   │   ├── test_muse_mic_ring.py
│   │   ├── test_muse_mirror.py
│   │   ├── test_muse_mirror_adapter.py
│   │   ├── test_muse_mirror_audio.py
│   │   ├── test_muse_mirror_iris.py
│   │   ├── test_muse_mirror_qt.py
│   │   ├── test_muse_mirror_text.py
│   │   ├── test_muse_options.py
│   │   ├── test_muse_passcode.py
│   │   ├── test_muse_photo_note.py
│   │   ├── test_muse_pixel_canvas.py
│   │   ├── test_muse_pixel_perf.py
│   │   ├── test_muse_pmu.py
│   │   ├── test_muse_ptt_ui.py
│   │   ├── test_muse_reply_audio_gap.py
│   │   ├── test_muse_reply_progress.py
│   │   ├── test_muse_resend.py
│   │   ├── test_muse_restart.py
│   │   ├── test_muse_rotation_settings.py
│   │   ├── test_muse_serial_chat.py
│   │   ├── test_muse_snap.py
│   │   ├── test_muse_spk_dsp.py
│   │   ├── test_muse_stack.py
│   │   ├── test_muse_status_conn.py
│   │   ├── test_muse_subs.py
│   │   ├── test_muse_theme.py
│   │   ├── test_muse_theme_settings.py
│   │   ├── test_muse_vdirty.py
│   │   ├── test_muse_video.py
│   │   ├── test_muse_video_fit.py
│   │   ├── test_muse_voice_call.py
│   │   ├── test_muse_voice_note.py
│   │   ├── test_muse_voice_note_backlog.py
│   │   ├── test_muse_wakeword.py
│   │   ├── test_muse_watcher_controls.py
│   │   ├── test_muse_wifi_keeper.py
│   │   ├── test_muse_wifi_typed_hidden.py
│   │   ├── test_musegadgetstest_vp8_loops.py
│   │   ├── test_musegadgetstest_x264_loops.py
│   │   ├── test_network_proxy.py
│   │   ├── test_network_proxy_console.py
│   │   ├── test_noise_core.py
│   │   ├── test_noise_core_inplace.py
│   │   ├── test_noise_device_key_attestation_worker.py
│   │   ├── test_noise_device_key_handshake.py
│   │   ├── test_nopsram_overlays.py
│   │   ├── test_olighker_epd420.py
│   │   ├── test_opengnd_controls.py
│   │   ├── test_ostb_echoear_input.py
│   │   ├── test_owner_data.py
│   │   ├── test_owner_marks_at_boot.py
│   │   ├── test_owner_reads.py
│   │   ├── test_owner_reset.py
│   │   ├── test_p4_csi_camera.py
│   │   ├── test_pair_confirm_console.py
│   │   ├── test_pairing_back_gesture.py
│   │   ├── test_pairing_fresh_press.py
│   │   ├── test_persona.c
│   │   ├── test_picture_decoders.py
│   │   ├── test_pixel_alpha_export.py
│   │   ├── test_pixel_art.py
│   │   ├── test_pixel_authority_recovery.py
│   │   ├── test_pixel_avatar_cli.py
│   │   ├── test_pixel_backend.py
│   │   ├── test_pixel_compiler_integration.py
│   │   ├── test_pixel_identity.py
│   │   ├── test_pixel_owner_journals.py
│   │   ├── test_power_sweep_host.py
│   │   ├── test_power_test.py
│   │   ├── test_power_test_board.py
│   │   ├── test_power_test_bsp.py
│   │   ├── test_power_test_config.py
│   │   ├── test_ppk2_backend.py
│   │   ├── test_ppk2_cleanup.py
│   │   ├── test_ppk2_drain.py
│   │   ├── test_ppk2_profile.py
│   │   ├── test_ppk2_receiver.py
│   │   ├── test_product_hooks.py
│   │   ├── test_ptt_minrise.py
│   │   ├── test_qemu_wg1200_boot.py
│   │   ├── test_redact.py
│   │   ├── test_respeaker_audio.py
│   │   ├── test_respeaker_xvf3800_audio.py
│   │   ├── test_restart_stack.py
│   │   ├── test_reterminal_battery.py
│   │   ├── test_roller_selection.py
│   │   ├── test_rom_tjpgd.py
│   │   ├── test_satellite1_audio.py
│   │   ├── test_scanned_panel_prompt.py
│   │   ├── test_sdk_token_file.py
│   │   ├── test_sdkconfig_rename.py
│   │   ├── test_secure_random.py
│   │   ├── test_session_image.py
│   │   ├── test_setup_ble_before_vm.py
│   │   ├── test_setup_ota_round.py
│   │   ├── test_signing_key.py
│   │   ├── test_sim_harness_asserts.py
│   │   ├── test_simulator_avatar_selection.py
│   │   ├── test_speaking_animation.py
│   │   ├── test_spotpear_pcm.py
│   │   ├── test_stackchan_body_power.py
│   │   ├── test_stackchan_motion.py
│   │   ├── test_sticky_power_test.py
│   │   ├── test_stopwatch_controls.py
│   │   ├── test_stopwatch_power.py
│   │   ├── test_stopwatch_rotation.py
│   │   ├── test_stuck_watch.py
│   │   ├── test_subs_passcode.py
│   │   ├── test_subs_unproven.py
│   │   ├── test_timer_app.py
│   │   ├── test_tinyh264_knob_builds.py
│   │   ├── test_tinyh264_knobs.py
│   │   ├── test_tinyh264_pie.py
│   │   ├── test_token_logs.py
│   │   ├── test_token_rotation_restart.py
│   │   ├── test_touch_privacy.py
│   │   ├── test_tsan_run.py
│   │   ├── test_tunnel_relay.py
│   │   ├── test_typed_wifi_kind.py
│   │   ├── test_ui_fb_bands.py
│   │   ├── test_version.py
│   │   ├── test_video_admit.py
│   │   ├── test_video_crop.py
│   │   ├── test_video_route.py
│   │   ├── test_video_untrusted.py
│   │   ├── test_viewe_smartring_plus.py
│   │   ├── test_vm_select_vectors.py
│   │   ├── test_voice_board_selection.py
│   │   ├── test_volume_swipe.py
│   │   ├── test_wake_word_config.py
│   │   ├── test_wasm_apps.py
│   │   ├── test_watchdogs.py
│   │   ├── test_waveshare_185b_board.py
│   │   ├── test_waveshare_185b_power.py
│   │   ├── test_waveshare_s3_lcd19.py
│   │   ├── test_waveshare_s3_lcd35.py
│   │   ├── test_waveshare_touch_hold.py
│   │   ├── test_weak_symbols.py
│   │   ├── test_web_flasher.py
│   │   ├── test_wg1200_card_prompt.py
│   │   ├── test_wg1200_dualboot.py
│   │   ├── test_wg1200_gps.py
│   │   ├── test_wg1200_ports.py
│   │   ├── test_wifi_join_auth.py
│   │   ├── test_wifi_portal.py
│   │   ├── test_wifi_reconnect_unpin.py
│   │   ├── test_wifi_rejoin_shortcut.py
│   │   ├── test_wifi_trial.py
│   │   ├── test_wipe_before_free.py
│   │   ├── test_ws_mask.py
│   │   ├── test_xiao_147.py
│   │   ├── test_xiao_amoled_power.py
│   │   ├── theme_settings_harness.c
│   │   ├── timer_app_harness.c
│   │   ├── tinyh264_knobs_harness.c
│   │   ├── tinyh264_pie_harness.c
│   │   ├── tinyh264_vui_lean_harness.c
│   │   ├── tsan_run.py
│   │   ├── tunnel_relay_forward_harness.c
│   │   ├── tunnel_relay_harness.c
│   │   ├── ui_fb_bands_harness.c
│   │   ├── vdec_stale_harness.c
│   │   ├── video_crop_harness.c
│   │   ├── video_fill_harness.c
│   │   ├── video_route_harness.c
│   │   ├── video_seams_harness.c
│   │   ├── video_wifi_gate_harness.c
│   │   ├── voice_pe_call_harness.c
│   │   ├── waveshare_185b_board_harness.c
│   │   ├── waveshare_185b_power_harness.c
│   │   ├── wifi_mgr_join_harness.c
│   │   ├── wifi_portal_page.test.mjs
│   │   ├── ws_mask_harness.c
│   │   ├── xiao_147_touch_harness.c
│   │   └── xiao_amoled_power_harness.c
│   ├── tools/
│   │   ├── coexist/
│   │   │   ├── bench/
│   │   │   │   ├── bench_server.py
│   │   │   │   ├── ble_tput.py
│   │   │   │   ├── run_variant.sh
│   │   │   │   └── serial_log.py
│   │   │   ├── README.md
│   │   │   ├── sdkconfig.bench
│   │   │   ├── sdkconfig.bench-quick
│   │   │   ├── sdkconfig.ble-bench
│   │   │   ├── sdkconfig.ble-mem
│   │   │   ├── sdkconfig.ble-persist
│   │   │   ├── sdkconfig.ctrl-flash
│   │   │   ├── sdkconfig.net-internal16
│   │   │   ├── sdkconfig.nimble-tuned
│   │   │   ├── sdkconfig.tcp128
│   │   │   ├── sdkconfig.tx-by-ref
│   │   │   └── sdkconfig.wifi-trim
│   │   ├── muse/
│   │   │   ├── devices/
│   │   │   │   └── sensecap-watcher.png
│   │   │   ├── anim.c
│   │   │   ├── app.py
│   │   │   ├── avatar.py
│   │   │   ├── avatar_clips.py
│   │   │   ├── avatar_prompt.md
│   │   │   ├── AVATAR_RECIPE.md
│   │   │   ├── ble_setup.html
│   │   │   ├── board.sh
│   │   │   ├── chat.py
│   │   │   ├── gen_cjk_font.sh
│   │   │   ├── gen_cjk_noto_font.sh
│   │   │   ├── gen_eink_fonts.sh
│   │   │   ├── gen_ellipsis_font.sh
│   │   │   ├── gen_emoji_font.py
│   │   │   ├── gen_ui_assets.py
│   │   │   ├── iris_bench.py
│   │   │   ├── make_gifs.py
│   │   │   ├── mcuboot_wrap.py
│   │   │   ├── mirror.py
│   │   │   ├── mirror_audio.py
│   │   │   ├── mirror_iris.py
│   │   │   ├── monitor.py
│   │   │   ├── paced_esptool.py
│   │   │   ├── pixel_avatar.py
│   │   │   ├── ports.py
│   │   │   ├── power.py
│   │   │   ├── preview.c
│   │   │   ├── replay_vocat_touch.py
│   │   │   ├── requirements-mirror.txt
│   │   │   ├── shot.py
│   │   │   ├── snap.py
│   │   │   └── uidump.py
│   │   ├── power/
│   │   │   ├── __init__.py
│   │   │   ├── bench_ppk2.py
│   │   │   ├── iris_console.py
│   │   │   ├── km003c_backend.py
│   │   │   ├── km003c_ptest.py
│   │   │   ├── power_sweep.py
│   │   │   ├── ppk2_backend.py
│   │   │   ├── ppk2_control.py
│   │   │   ├── ppk2_profile.py
│   │   │   ├── ppk2_receiver.py
│   │   │   ├── ppk2_session.py
│   │   │   ├── ppk2_stats.py
│   │   │   └── requirements.txt
│   │   ├── av60.py
│   │   ├── board.sh
│   │   ├── flash_backup.py
│   │   ├── gatt_dbhash.py
│   │   ├── gen_epaper_154g_caption_font.sh
│   │   ├── gen_happy_anim.py
│   │   ├── gen_olighker_card_font.py
│   │   ├── gen_olighker_cjk_font.py
│   │   ├── gen_olighker_ink_table.py
│   │   ├── image_for_display.py
│   │   ├── mg_ble_client.py
│   │   ├── mg_confirm.py
│   │   ├── qemu_wg1200_boot.py
│   │   ├── redact.py
│   │   ├── requirements-bench.txt
│   │   ├── stuck_watch.py
│   │   ├── verify_commit.sh
│   │   ├── wg1200_dualboot.sh
│   │   └── wg1200_unit.py
│   ├── .gitignore
│   ├── AGENTS.md
│   ├── CMakeLists.txt
│   ├── partitions.csv
│   ├── partitions_c3_oled_042.csv
│   ├── partitions_cyd_4mb.csv
│   ├── partitions_mosaico.csv
│   ├── partitions_mosaico_vibe2.csv
│   ├── partitions_muse.csv
│   ├── partitions_muse_175c_32mb.csv
│   ├── partitions_muse_8mb.csv
│   ├── partitions_opengnd_sku01.csv
│   ├── partitions_waveshare_c6_lcd_147.csv
│   ├── partitions_wg1200_dualboot.csv
│   ├── README.md
│   ├── sdkconfig.defaults
│   ├── sdkconfig.defaults.esp32
│   ├── sdkconfig.defaults.esp32c5
│   ├── sdkconfig.defaults.esp32c61
│   └── version.txt
├── firmware-bin/
│   ├── muse-gadget.bin
│   └── SHA256SUMS
├── outils/
│   ├── experts/
│   │   ├── apprend_carte.c
│   │   ├── apprend_parler.py
│   │   ├── apprend_pc.py
│   │   ├── experts.bin
│   │   ├── export_experts.py
│   │   ├── genere_savoir.py
│   │   ├── orbe_engram_q8.h
│   │   ├── reentraine.py
│   │   ├── savoir_philo.json
│   │   └── transformer_q8.h
│   └── voix/
│       ├── __pycache__/
│       │   └── intentions.cpython-312.pyc
│       ├── banque_voix.py
│       ├── calibre_dtw.py
│       ├── ecoute_commun.py
│       ├── ecoute_entete.py
│       ├── entraine_ecoute.py
│       ├── fabrique_voix.py
│       ├── intentions.py
│       └── README_ALLEMANE.md
├── photos/
│   ├── assets/
│   │   ├── genesis-architecture.svg
│   │   ├── genesis-cycle.svg
│   │   ├── genesis-modular.svg
│   │   ├── orbe-concept.webp
│   │   └── orbe-iphone-capture.webp
│   ├── evidence/
│   │   ├── orbe-face-details-1280.png
│   │   ├── orbe-face-details-390.png
│   │   ├── orbe-recrutement-20261214.png
│   │   └── pulse-visible.png
│   └── firmware/
│       └── orbe-pulse.png
├── projet/
│   └── firmware/
│       └── esp32s3-175/
│           ├── flash-bleu.ps1
│           ├── flash-modeles.ps1
│           ├── flash-pack.ps1
│           ├── flash-table.ps1
│           └── rebuild-all.sh
├── protocols/
│   ├── test-vectors/
│   │   ├── mg-framed-v1.json
│   │   ├── mg-haptic-v1.json
│   │   ├── mg-session-seal-v1.json
│   │   ├── mg-session-v1.json
│   │   ├── mg-skills-v2.json
│   │   ├── mg-subtitle-v1.json
│   │   ├── mg-token-proof-v1.json
│   │   ├── mg-update-v2.json
│   │   ├── mg_framed_ref.py
│   │   ├── mg_session_ref.py
│   │   ├── mg_session_seal_ref.py
│   │   ├── mg_skills_ref.py
│   │   ├── mg_subtitle_ref.py
│   │   ├── mg_token_proof_ref.py
│   │   ├── mg_update_ref.py
│   │   ├── README.md
│   │   └── vm-select-v1.json
│   ├── DEVICE.md
│   ├── ERROR_REPORT.md
│   ├── mgcommands.h
│   ├── MIRROR.md
│   ├── PIXEL_AVATAR.md
│   ├── README.md
│   ├── UI.md
│   └── VIDEO.md
├── reports/
│   ├── appel-references-son-175c-2026-12-24.txt
│   ├── APPORTS-SPYKORBE-2026-12-23.md
│   ├── audit-approfondi-2026-12-23.md
│   ├── campaign-175c-a647-2026-12-23.txt
│   ├── campaign-175c-ea10-2026-12-23.txt
│   ├── campaign-175c-fab4-2026-12-23.txt
│   ├── correctifs-issues-2026-12-23.md
│   ├── ecoute-voix-175c-2026-12-24.txt
│   ├── ISSUES_TRAITEMENT_2026-12-23.md
│   ├── llm-p4-sur-175c-2026-12-23.txt
│   ├── llm-voix-2026-12-24.txt
│   ├── monitor-snn-wm-2026-12-23.txt
│   ├── outils-muse-175c-2026-12-24.txt
│   ├── parle_savoir_resultat.json
│   ├── PLAN-2026-12-23.md
│   ├── PLAN_FUSION_SNN_JEPA_LLM_VOCAL_2026-12-23.md
│   ├── RAPPORT-SESSION-2026-12-23.md
│   ├── reentrainement-llm-2026-12-23.json
│   ├── SPEC_PAS_EVENEMENTIEL_SNN_2026-12-22.md
│   ├── test-borg-2026-12-23.md
│   ├── test_borg.py
│   ├── test_borg2.py
│   ├── touche-duo-175c-2026-12-24.txt
│   ├── voix-pack-tuile-175c-2026-12-23.txt
│   ├── voix-reelle-175c-2026-12-24.txt
│   └── voix-timbre-175c-2026-12-23.txt
├── voice-samples/
│   ├── gilles_low_samples_speaker_0.mp3
│   ├── mls_medium_samples_speaker_0.mp3
│   ├── mls_medium_samples_speaker_1.mp3
│   ├── siwis_medium_samples_speaker_0.mp3
│   ├── tom_medium_samples_speaker_0.mp3
│   ├── upmc_medium_samples_speaker_0.mp3
│   └── upmc_medium_samples_speaker_1.mp3
├── xplat/
│   ├── ble_commands/
│   │   ├── include/
│   │   │   ├── ble_client.h
│   │   │   └── ble_commands.h
│   │   └── src/
│   │       └── ble_commands.c
│   ├── include/
│   │   └── rv_xpulp.h
│   ├── lc3fx/
│   │   ├── include/
│   │   │   ├── lc3.h
│   │   │   └── lc3_private.h
│   │   ├── src/
│   │   │   ├── attdet.c
│   │   │   ├── attdet.h
│   │   │   ├── bits.c
│   │   │   ├── bits.h
│   │   │   ├── bwdet.c
│   │   │   ├── bwdet.h
│   │   │   ├── common.h
│   │   │   ├── energy.c
│   │   │   ├── energy.h
│   │   │   ├── fxmath.h
│   │   │   ├── lc3.c
│   │   │   ├── ltpf.c
│   │   │   ├── ltpf.h
│   │   │   ├── mdct.c
│   │   │   ├── mdct.h
│   │   │   ├── plc.c
│   │   │   ├── plc.h
│   │   │   ├── sns.c
│   │   │   ├── sns.h
│   │   │   ├── spec.c
│   │   │   ├── spec.h
│   │   │   ├── tables.c
│   │   │   ├── tables.h
│   │   │   ├── tns.c
│   │   │   └── tns.h
│   │   ├── LICENSE
│   │   ├── README.md
│   │   └── VENDORED.md
│   ├── liblc3/
│   │   ├── include/
│   │   │   ├── lc3.h
│   │   │   └── lc3_private.h
│   │   ├── src/
│   │   │   ├── attdet.c
│   │   │   ├── attdet.h
│   │   │   ├── bits.c
│   │   │   ├── bits.h
│   │   │   ├── bwdet.c
│   │   │   ├── bwdet.h
│   │   │   ├── common.h
│   │   │   ├── energy.c
│   │   │   ├── energy.h
│   │   │   ├── fastmath.h
│   │   │   ├── lc3.c
│   │   │   ├── ltpf.c
│   │   │   ├── ltpf.h
│   │   │   ├── ltpf_arm.h
│   │   │   ├── ltpf_neon.h
│   │   │   ├── mdct.c
│   │   │   ├── mdct.h
│   │   │   ├── mdct_neon.h
│   │   │   ├── plc.c
│   │   │   ├── plc.h
│   │   │   ├── sns.c
│   │   │   ├── sns.h
│   │   │   ├── spec.c
│   │   │   ├── spec.h
│   │   │   ├── tables.c
│   │   │   ├── tables.h
│   │   │   ├── tables_mask.h
│   │   │   ├── tns.c
│   │   │   └── tns.h
│   │   ├── tools/
│   │   │   └── trim_tables.py
│   │   ├── LICENSE
│   │   └── README.md
│   ├── libsbc/
│   │   ├── include/
│   │   │   └── sbc.h
│   │   ├── src/
│   │   │   ├── bits.c
│   │   │   ├── bits.h
│   │   │   └── sbc.c
│   │   ├── LICENSE
│   │   └── README.md
│   ├── libvpx_vp8/
│   │   ├── src/
│   │   │   ├── vp8/
│   │   │   │   ├── common/
│   │   │   │   │   ├── generic/
│   │   │   │   │   │   └── systemdependent.c
│   │   │   │   │   ├── xtensa/
│   │   │   │   │   │   └── bilinear_pie.S
│   │   │   │   │   ├── alloccommon.c
│   │   │   │   │   ├── alloccommon.h
│   │   │   │   │   ├── blockd.c
│   │   │   │   │   ├── blockd.h
│   │   │   │   │   ├── coefupdateprobs.h
│   │   │   │   │   ├── common.h
│   │   │   │   │   ├── default_coef_probs.h
│   │   │   │   │   ├── dequantize.c
│   │   │   │   │   ├── entropy.c
│   │   │   │   │   ├── entropy.h
│   │   │   │   │   ├── entropymode.c
│   │   │   │   │   ├── entropymode.h
│   │   │   │   │   ├── entropymv.c
│   │   │   │   │   ├── entropymv.h
│   │   │   │   │   ├── extend.c
│   │   │   │   │   ├── extend.h
│   │   │   │   │   ├── filter.c
│   │   │   │   │   ├── filter.h
│   │   │   │   │   ├── findnearmv.c
│   │   │   │   │   ├── findnearmv.h
│   │   │   │   │   ├── header.h
│   │   │   │   │   ├── idct_blk.c
│   │   │   │   │   ├── idctllm.c
│   │   │   │   │   ├── invtrans.h
│   │   │   │   │   ├── loopfilter.h
│   │   │   │   │   ├── loopfilter_filters.c
│   │   │   │   │   ├── mbpitch.c
│   │   │   │   │   ├── mgx_mem.h
│   │   │   │   │   ├── modecont.c
│   │   │   │   │   ├── modecont.h
│   │   │   │   │   ├── mv.h
│   │   │   │   │   ├── onyxc_int.h
│   │   │   │   │   ├── onyxd.h
│   │   │   │   │   ├── ppflags.h
│   │   │   │   │   ├── quant_common.c
│   │   │   │   │   ├── quant_common.h
│   │   │   │   │   ├── reconinter.c
│   │   │   │   │   ├── reconinter.h
│   │   │   │   │   ├── reconintra.c
│   │   │   │   │   ├── reconintra.h
│   │   │   │   │   ├── reconintra4x4.c
│   │   │   │   │   ├── reconintra4x4.h
│   │   │   │   │   ├── rtcd.c
│   │   │   │   │   ├── setupintrarecon.c
│   │   │   │   │   ├── setupintrarecon.h
│   │   │   │   │   ├── swapyv12buffer.c
│   │   │   │   │   ├── swapyv12buffer.h
│   │   │   │   │   ├── systemdependent.h
│   │   │   │   │   ├── threading.h
│   │   │   │   │   ├── treecoder.c
│   │   │   │   │   ├── treecoder.h
│   │   │   │   │   ├── vp8_entropymodedata.h
│   │   │   │   │   └── vp8_loopfilter.c
│   │   │   │   ├── decoder/
│   │   │   │   │   ├── dboolhuff.c
│   │   │   │   │   ├── dboolhuff.h
│   │   │   │   │   ├── decodeframe.c
│   │   │   │   │   ├── decodemv.c
│   │   │   │   │   ├── decodemv.h
│   │   │   │   │   ├── decoderthreading.h
│   │   │   │   │   ├── detokenize.c
│   │   │   │   │   ├── detokenize.h
│   │   │   │   │   ├── onyxd_if.c
│   │   │   │   │   ├── onyxd_int.h
│   │   │   │   │   └── treereader.h
│   │   │   │   └── vp8_dx_iface.c
│   │   │   ├── vpx/
│   │   │   │   ├── internal/
│   │   │   │   │   └── vpx_codec_internal.h
│   │   │   │   ├── src/
│   │   │   │   │   ├── vpx_codec.c
│   │   │   │   │   ├── vpx_decoder.c
│   │   │   │   │   └── vpx_image.c
│   │   │   │   ├── vp8.h
│   │   │   │   ├── vp8dx.h
│   │   │   │   ├── vpx_codec.h
│   │   │   │   ├── vpx_decoder.h
│   │   │   │   ├── vpx_encoder.h
│   │   │   │   ├── vpx_ext_ratectrl.h
│   │   │   │   ├── vpx_frame_buffer.h
│   │   │   │   ├── vpx_image.h
│   │   │   │   ├── vpx_integer.h
│   │   │   │   └── vpx_tpl.h
│   │   │   ├── vpx_dsp/
│   │   │   │   ├── intrapred.c
│   │   │   │   ├── vpx_dsp_common.h
│   │   │   │   ├── vpx_dsp_rtcd.c
│   │   │   │   └── vpx_filter.h
│   │   │   ├── vpx_mem/
│   │   │   │   ├── include/
│   │   │   │   │   └── vpx_mem_intrnl.h
│   │   │   │   ├── vpx_mem.c
│   │   │   │   └── vpx_mem.h
│   │   │   ├── vpx_ports/
│   │   │   │   ├── compiler_attributes.h
│   │   │   │   ├── mem.h
│   │   │   │   ├── system_state.h
│   │   │   │   ├── vpx_once.h
│   │   │   │   └── vpx_timer.h
│   │   │   ├── vpx_scale/
│   │   │   │   ├── generic/
│   │   │   │   │   ├── yv12config.c
│   │   │   │   │   └── yv12extend.c
│   │   │   │   ├── vpx_scale.h
│   │   │   │   ├── vpx_scale_rtcd.c
│   │   │   │   └── yv12config.h
│   │   │   ├── vpx_util/
│   │   │   │   └── vpx_pthread.h
│   │   │   ├── vp8_rtcd.h
│   │   │   ├── vpx_config.c
│   │   │   ├── vpx_config.h
│   │   │   ├── vpx_dsp_rtcd.h
│   │   │   ├── vpx_scale_rtcd.h
│   │   │   └── vpx_version.h
│   │   ├── AUTHORS
│   │   ├── LICENSE
│   │   ├── PATENTS
│   │   └── README.md
│   ├── mg_device_session/
│   │   ├── include/
│   │   │   ├── mg_device_session.h
│   │   │   └── mg_session_seal.h
│   │   ├── src/
│   │   │   ├── mg_device_session.c
│   │   │   └── mg_session_seal.c
│   │   ├── tests/
│   │   │   ├── gen_seal_vectors.py
│   │   │   ├── run.sh
│   │   │   ├── sim_session.c
│   │   │   ├── test_seal.c
│   │   │   └── test_session.py
│   │   └── README.md
│   ├── mg_link_setup/
│   │   ├── include/
│   │   │   ├── mg_link_setup.h
│   │   │   ├── mg_token_proof.h
│   │   │   ├── mgls_config.h
│   │   │   ├── mgls_crypto.h
│   │   │   └── mgls_store.h
│   │   ├── src/
│   │   │   ├── crypto/
│   │   │   │   ├── mgls_crypto_builtin.c
│   │   │   │   ├── mgls_crypto_psa.c
│   │   │   │   ├── mgls_uecc.c
│   │   │   │   └── mgls_uecc_config.h
│   │   │   ├── mg_link_setup.c
│   │   │   ├── mg_token_proof.c
│   │   │   ├── mgls_store.c
│   │   │   ├── mgls_util.c
│   │   │   └── mgls_util.h
│   │   ├── tests/
│   │   │   ├── gen_vectors.py
│   │   │   ├── phone.py
│   │   │   ├── run.sh
│   │   │   ├── sim.c
│   │   │   ├── test_e2e.py
│   │   │   ├── test_e2e_wifi.py
│   │   │   └── test_unit.c
│   │   ├── third_party/
│   │   │   └── micro-ecc/
│   │   │       ├── asm_arm.inc
│   │   │       ├── asm_arm_mult_square.inc
│   │   │       ├── asm_arm_mult_square_umaal.inc
│   │   │       ├── curve-specific.inc
│   │   │       ├── LICENSE.txt
│   │   │       ├── platform-specific.inc
│   │   │       ├── README.md
│   │   │       ├── types.h
│   │   │       ├── uECC.c
│   │   │       ├── uECC.h
│   │   │       └── uECC_vli.h
│   │   ├── tools/
│   │   │   ├── qemu/
│   │   │   │   ├── bench_rv32.c
│   │   │   │   ├── crt0.S
│   │   │   │   ├── link.ld
│   │   │   │   └── run.sh
│   │   │   ├── size.sh
│   │   │   ├── size_main.c
│   │   │   ├── size_report.py
│   │   │   └── stack_report.py
│   │   ├── INTEGRATION.md
│   │   └── README.md
│   ├── mg_rng/
│   │   ├── include/
│   │   │   └── mg_rng.h
│   │   ├── src/
│   │   │   ├── mg_rng.c
│   │   │   └── mg_rng_lean.c
│   │   ├── tests/
│   │   │   ├── .gitignore
│   │   │   ├── cutoffs.py
│   │   │   ├── lean_model.py
│   │   │   ├── run.sh
│   │   │   ├── test_rng.c
│   │   │   └── test_rng_lean.c
│   │   └── README.md
│   ├── tests/
│   │   ├── fuzz_decode.c
│   │   ├── h264_corpus.py
│   │   ├── h264_tool.c
│   │   ├── lc3_tool.c
│   │   ├── run_tests.py
│   │   ├── sbc_tool.c
│   │   ├── signal.h
│   │   └── test_rv_xpulp.c
│   ├── tinyh264/
│   │   ├── src/
│   │   │   ├── basetype.h
│   │   │   ├── h264bsd_byte_stream.c
│   │   │   ├── h264bsd_byte_stream.h
│   │   │   ├── h264bsd_cavlc.c
│   │   │   ├── h264bsd_cavlc.h
│   │   │   ├── h264bsd_cfg.h
│   │   │   ├── h264bsd_conceal.c
│   │   │   ├── h264bsd_conceal.h
│   │   │   ├── h264bsd_container.h
│   │   │   ├── h264bsd_deblocking.c
│   │   │   ├── h264bsd_deblocking.h
│   │   │   ├── h264bsd_decoder.c
│   │   │   ├── h264bsd_decoder.h
│   │   │   ├── h264bsd_dpb.c
│   │   │   ├── h264bsd_dpb.h
│   │   │   ├── h264bsd_image.c
│   │   │   ├── h264bsd_image.h
│   │   │   ├── h264bsd_inter_mve.c
│   │   │   ├── h264bsd_inter_prediction.c
│   │   │   ├── h264bsd_inter_prediction.h
│   │   │   ├── h264bsd_interp_dsp.c
│   │   │   ├── h264bsd_interp_packed4.c
│   │   │   ├── h264bsd_interp_pie_s31.S
│   │   │   ├── h264bsd_intra_prediction.c
│   │   │   ├── h264bsd_intra_prediction.h
│   │   │   ├── h264bsd_lowmem.c
│   │   │   ├── h264bsd_macroblock_layer.c
│   │   │   ├── h264bsd_macroblock_layer.h
│   │   │   ├── h264bsd_nal_unit.c
│   │   │   ├── h264bsd_nal_unit.h
│   │   │   ├── h264bsd_neighbour.c
│   │   │   ├── h264bsd_neighbour.h
│   │   │   ├── h264bsd_packed4_ops.h
│   │   │   ├── h264bsd_pic_order_cnt.c
│   │   │   ├── h264bsd_pic_order_cnt.h
│   │   │   ├── h264bsd_pic_param_set.c
│   │   │   ├── h264bsd_pic_param_set.h
│   │   │   ├── h264bsd_reconstruct.c
│   │   │   ├── h264bsd_reconstruct.h
│   │   │   ├── h264bsd_sei.c
│   │   │   ├── h264bsd_sei.h
│   │   │   ├── h264bsd_seq_param_set.c
│   │   │   ├── h264bsd_seq_param_set.h
│   │   │   ├── h264bsd_slice_data.c
│   │   │   ├── h264bsd_slice_data.h
│   │   │   ├── h264bsd_slice_group_map.c
│   │   │   ├── h264bsd_slice_group_map.h
│   │   │   ├── h264bsd_slice_header.c
│   │   │   ├── h264bsd_slice_header.h
│   │   │   ├── h264bsd_storage.c
│   │   │   ├── h264bsd_storage.h
│   │   │   ├── h264bsd_stream.c
│   │   │   ├── h264bsd_stream.h
│   │   │   ├── h264bsd_strip.c
│   │   │   ├── h264bsd_transform.c
│   │   │   ├── h264bsd_transform.h
│   │   │   ├── h264bsd_util.c
│   │   │   ├── h264bsd_util.h
│   │   │   ├── h264bsd_vlc.c
│   │   │   ├── h264bsd_vlc.h
│   │   │   ├── h264bsd_vui.c
│   │   │   └── h264bsd_vui.h
│   │   ├── LICENSE
│   │   └── README.md
│   ├── tools/
│   │   └── hot_place.py
│   ├── PORTING-PERF.md
│   └── README.md
└── README.md
```
