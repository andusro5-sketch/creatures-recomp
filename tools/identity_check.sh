#!/bin/bash
# Recompiler identity check: runs scripted and random situations (title and high scores, the first world, the potion
# third world, the last file, the game's own pause, game over) twice -- pure 6502 emulation and recompiled
# C -- and compares the whole 64K RAM afterwards. Every line must say "0 diff".
#   usage: tools/identity_check.sh path/to/creatures-headless path/to/creatures_tape.bin [jobs]
# With MODE=cov it instead collects coverage (.cov) and executed-code images (.img) for tools/recomp.py.
H=${1:?creatures-headless}; T=${2:?creatures_tape.bin}; J=${3:-2}; D=${OUT:-identity_out}; mkdir -p "$D"
S="$D/start.txt"; printf '0 -\n700 C\n710 -\n1000 C\n1010 -\n' > "$S"            # title: fire, "get ready": fire
P="$D/pause.txt"; printf '0 -\n700 C\n710 -\n1000 C\n1010 -\n1400 R\n1600 -\n1700 P\n1710 -\n1900 P\n1910 -\n2000 R\n' > "$P"
list() {
  echo "title|8000|"
  for s in 1 2 3 4 5 6; do echo "world1_$s|9000|-i $S -r $s"; done
  for s in 7 8; do echo "world1_lives_$s|20000|-i $S -r $s -lives"; done
  echo "gameover|30000|-i $S -p 1100:B7BF=00 -r 9"
  echo "pause|2600|-i $P"
  for s in 1 2 3; do echo "world3_$s|9000|-i $S -file 7 -r $((s+30))"; done
  for s in 1 2; do echo "file10_$s|6000|-i $S -file 10 -r $((s+40))"; done
  echo "music_on|9000|-i $S -r 1 -music 1"
  echo "load_hold|9000|-i $S -r 2 -hold 150 -skip 1500"        # the front end's 3 s on the "LOADING" screen                  # music in the levels on (the port's setting)
  echo "allparts_1|24000|-i $S -r 5 -lives -skip 1500"     # every part, start to ending (-skip ends each part)
  echo "allparts_2|26000|-i $S -r 7 -lives -skip 2200"
}
run() {
  IFS='|' read n f a <<< "$1"
  if [ "$MODE" = cov ]; then "$H" "$T" $f $a -noport -cov "$D/$n.cov" -cimg "$D/$n.img" > "$D/$n.log" 2>&1
  else "$H" "$T" $f $a -noport -dumpram "$D/$n.ref" >/dev/null 2>&1; "$H" "$T" $f $a -dumpram "$D/$n.rc" > "$D/$n.rlog" 2>&1
       echo "$n: $(cmp -l "$D/$n.ref" "$D/$n.rc" | wc -l) diff, $(grep -o '[0-9.]*% of' "$D/$n.rlog") native"; fi
}
export -f run; export H T D MODE
list | xargs -P "$J" -I{} bash -c 'run "{}"' | sort
