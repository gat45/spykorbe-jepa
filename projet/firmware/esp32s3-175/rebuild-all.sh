set -e
B=/mnt/h/memllm/muse-spyke-orbe-claude/firmware/esp32s3-175/bleu
bash /mnt/h/memllm/.wsl-tmp/try-dfff.sh > /tmp/try.log 2>&1; grep -E "Error|assert" /tmp/try.log && exit 1 || true
cd /home/videl/try-dfff/esp32
python3 $B/call_register.py $PWD
bash /mnt/h/memllm/.wsl-tmp/apply-cf-dfff.sh > /dev/null
bash /mnt/h/memllm/.wsl-tmp/post-cf.sh > /dev/null
python3 $B/snn_wm.py $PWD
python3 $B/perf.py $PWD
python3 $B/journal.py $PWD
python3 $B/notes.py $PWD
python3 $B/weights.py $PWD
# shell_eq.py retire 23/12 : faces non planes, 2 aretes ecrasees (0,0002) ; shell.h d origine = aires egales 0,7789
python3 $B/neurons_eq.py $PWD
python3 $B/snn_faces.py $PWD
python3 $B/refs.py $PWD
bash /mnt/h/memllm/.wsl-tmp/build-cr.sh
