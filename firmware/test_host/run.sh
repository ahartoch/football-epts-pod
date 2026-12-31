#!/bin/sh
# Tests the firmware logic on a computer (no pod needed): sh test_host/run.sh
set -e
cd "$(dirname "$0")"; T=$(mktemp -d)
cc -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -fsanitize=address,undefined -g -Istub -I../main \
   test_pod.c ../main/ep_bmi_sc.c ../main/ep_cal.c ../main/ep_logfmt.c ../main/ep_ubx.c -lm -o "$T/t"
"$T/t" "$T/S00007.EPT" $1
python3 test_convert.py "$T/S00007.EPT"
