#!/bin/bash
# FBNeo PS5 host tests: the real port code (main-boot, shims, frontend, FBNeo's core; the installer and the helper)
# on Linux, with the PS5 calls faked by host/sce_host.cpp. A scripted pad drives the app; flips are de-tiled to PPM
# and checked. No real ROMs: tests/make_fake_set.py writes stand-in sets with the names and CRCs FBNeo expects;
# Pac-Man (vertical) and Ponpoko (horizontal, one button) get a tiny Z80 program (tests/data): a red screen, green
# while the joystick or the button is pressed.
set -u
cd "$(dirname "$0")/.."
BIN=$PWD/build/host/fbneo-ps5-host
INSTALLER=$PWD/build/host/fbneo-ps5-installer
HELPER=$PWD/build/host/fbneo-ps5-helper
HEADLESS=$PWD/build/host/fbneo_headless
# ports nobody listens on, so the app's ordinary runs find no helper and no ELF loader
export FBNEO_HELPER_PORT=$((20000 + RANDOM % 10000)) FBNEO_ELFLDR_PORT=$((30000 + RANDOM % 10000)) FBNEO_JB_NO_OTHERS=1
# the debug logs are off by default (1.9.1): the tests read boot.log, so here a settings file without the key means on
export FBNEO_LOGS_DEFAULT=1
CHECK="python3 $PWD/tests/check_ppm.py"
RECT="python3 $PWD/tests/check_rect.py"
FAKE="python3 $PWD/tests/make_fake_set.py $HEADLESS"
WORK=${WORK:-$(mktemp -d)}
ONLY=${ONLY:-}
VER=$(sed -n 's/^VERSION ?= //p' Makefile)
PASS=0
FAIL=0

# pad bits
CROSS=4000; CIRCLE=2000; TRIANGLE=1000; SQUARE=8000; UP=10; DOWN=40; RIGHT=20; LEFT=80; L2=100; R2=200; L3R3=6
L1=400; R1=800; L3=2; R3=4
OPTIONS=8; TOUCH=100000
L2UP=$(printf %x $((0x$L2 | 0x$UP))); L2DOWN=$(printf %x $((0x$L2 | 0x$DOWN))); L2R2=$(printf %x $((0x$L2 | 0x$R2)))
# pause menu: L3+R3, then Up from "Resume" wraps to "Quit FBNeo PS5"
QUITAT() { echo "$1:$L3R3;$(($1 + 2)):0;$(($1 + 10)):$UP;$(($1 + 12)):0;$(($1 + 20)):$CROSS;$(($1 + 22)):0"; }
SHELFQUIT_AT() { echo "$1:$OPTIONS;$(($1 + 2)):0;$(($1 + 10)):$CROSS;$(($1 + 12)):0"; }
# the pause menu (L3 + R3) from frame $1: Down x9 to Settings (Netplay follows Test switch), Cross; then Down x$2 from Shader, then $3 (Right or Cross);
# Circle (settings), Circle (resume)
PAUSE_SETTINGS() {
	local t=$1 p="$1:$L3R3;$(($1 + 2)):0"
	t=$((t + 10))
	for i in $(seq 1 9); do p="$p;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
	p="$p;$t:$CROSS;$((t + 2)):0"; t=$((t + 12))
	for i in $(seq 1 $2); do p="$p;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
	p="$p;$t:$3;$((t + 2)):0;$((t + 10)):$CIRCLE;$((t + 12)):0;$((t + 20)):$CIRCLE;$((t + 22)):0"
	echo "$p"
}
# Settings rows, Down from Shader (2.1): Button 1 is 12 down (2.3: Button 1..8, Coin, Start; 2.5: TATE mode after Aspect ratio; 2.6: Border after it),
# Choose players 22, Controller 1 23, Default controls 27

ok() { echo "  ok: $*"; PASS=$((PASS + 1)); }
bad() { echo "  FAIL: $*"; FAIL=$((FAIL + 1)); }
expect() { if eval "$1"; then ok "$2"; else bad "$2"; fi; }
want() { [ -z "$ONLY" ] || [[ " $ONLY " == *" $1 "* ]]; }
waitfor() { for i in $(seq 1 50); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
stop_helpers() { pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; pkill -f 'received.elf' 2>/dev/null; sleep 0.3; }

# the stand-in ROM sets, made once per work dir: sets/<name>/<zips>
SETS=$WORK/sets
mkset() { # name [make_fake_set options] -> $SETS/<name>/
	local name=$1
	shift
	if [ ! -d "$SETS/$name" ]; then
		mkdir -p "$SETS/$name"
		ASAN_OPTIONS=detect_leaks=0 $FAKE "$name" "$SETS/$name" "$@" >/dev/null 2>&1 || echo "  (could not make the set $name)"
	fi
}
PAC_PUT="--put pacman.6e=tests/data/pacman-test.6e --put 82s123.7f=tests/data/pacman-test.7f --put 82s126.4a=tests/data/pacman-test.4a --put pacman.5e= --put pacman.5f="
PON_PUT="--put ppokoj1.bin=tests/data/pacman-test.6e --put 82s123.7f=tests/data/pacman-test.7f --put 82s126.4a=tests/data/pacman-test.4a --put ppoko9.bin= --put ppoko10.bin="
mkset pacman $PAC_PUT
mkset ponpoko $PON_PUT
addset() { cp "$SETS/$1"/*.zip "$2/"; } # name roms-dir

newroot() {
	local t=$WORK/$1
	rm -rf "$t" && mkdir -p "$t/root/roms" "$t/dump"
	echo "shader=0" >"$t/root/fbneo-ps5.ini" # the plain picture: the colour checks expect it (group 12 tests the shaders)
	echo "$t"
}

run() { # dir pad dumps [args...]
	local t=$1 pad=$2 dumps=$3
	shift 3
	FBNEO_HOST_OFFLINE=${OFFLINE-1} FBNEO_COVER_URL=${COVER_URL-} \
	FBNEO_PS5_ROOT=$t/root FBNEO_PS5_HOMEBREW=$t/homebrew FBNEO_HOST_DUMP_DIR=$t/dump FBNEO_HOST_DUMP=$dumps \
		FBNEO_HOST_MAX_FLIPS=${MAXFLIPS-5000} FBNEO_HOST_PAD=$pad ASAN_OPTIONS=detect_leaks=0 timeout 180 "$BIN" "$@" >"$t/out.txt" 2>&1
	echo $?
}
nosan() { expect "! grep -q 'runtime error\|AddressSanitizer' $1/out.txt" "no sanitizer reports"; }

if want 1; then
echo "== 1. a vertical game from the command line (Pac-Man): picture turned upright, input, save state from the pause menu, quit"
T=$(newroot t1)
addset pacman "$T/root/roms"
rc=$(run "$T" "0:0;100:$UP;140:0;200:$L3R3;202:0;210:$DOWN;212:0;220:$CROSS;222:0;230:$CIRCLE;232:0;$(QUITAT 240)" "90,130" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'running pacman \"Pac-Man (Midway)\" (Pac-man), 60.000 fps (at 60 Hz, vsync), aspect 0.7500' $T/root/logs/boot.log" "FBNeo runs the set (60 Hz, a 3:4 monitor)"
expect "grep -q 'picture 224x288' $T/root/logs/boot.log" "the 288x224 screen is turned upright: 224x288"
expect "$RECT $T/dump/flip00090.ppm $T/root/logs/boot.log red >/dev/null" "red picture where the log says, black around it"
expect "grep -q -- '-> [0-9]*,0 810x1080' $T/root/logs/boot.log" "a tall picture: 810x1080 in the middle of the screen"
expect "$CHECK $T/dump/flip00130.ppm 960 540 green >/dev/null" "Up -> the game sees the joystick (green)"
expect "[ -f $T/root/states/pacman.state1 ]" "the pause menu's Save state wrote states/pacman.state1"
expect "grep -q 'save state 1: ok' $T/root/logs/boot.log" "logged the save"
expect "grep -q '\[burn\] FBNeo 1.0.0.3, [0-9]* drivers' $T/root/logs/boot.log" "the core's own log reaches boot.log"
nosan "$T"
fi

if want 2; then
echo "== 2. a horizontal game with a button (Ponpoko): Cross is button 1; save and load a state from the pause menu"
T=$(newroot t2)
addset ponpoko "$T/root/roms"
rc=$(run "$T" "0:0;40:$L3R3;42:0;48:$DOWN;50:0;56:$CROSS;58:0;64:$CIRCLE;66:0;100:$CROSS;140:0;160:$L3R3;162:0;168:$DOWN;170:0;176:$DOWN;178:0;184:$CROSS;186:0;$(QUITAT 210)" "90,130" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'running ponpoko \"Ponpoko\" (Pac-man), 60.000 fps (at 60 Hz, vsync), aspect 1.3333, 1 button(s)' $T/root/logs/boot.log" "a 4:3 game with one button"
expect "$RECT $T/dump/flip00090.ppm $T/root/logs/boot.log red >/dev/null" "red picture where the log says"
expect "grep -q -- '-> 240,0 1440x1080' $T/root/logs/boot.log" "a 4:3 picture: 1440x1080"
expect "$CHECK $T/dump/flip00130.ppm 960 540 green >/dev/null" "Cross -> button 1 (green)"
expect "grep -q 'load state 1: ok' $T/root/logs/boot.log" "the pause menu's Load state loaded it"
nosan "$T"
fi

if want 3; then
echo "== 3. the library: sets by name, parents and BIOS sets found, incomplete sets hidden, the check cached"
T=$(newroot t3)
addset pacman "$T/root/roms"
mkdir -p "$T/root/roms/more"
addset ponpoko "$T/root/roms/more"
mkset mslug
cp "$SETS/mslug/mslug.zip" "$T/root/roms/" # Metal Slug without neogeo.zip: incomplete
echo "not a rom set" >"$T/root/roms/notfbneo.txt"
python3 -c "import zipfile; zipfile.ZipFile('$T/root/roms/unknownset.zip','w').writestr('x.bin', b'1')"
# the shelf: Pac-Man, Ponpoko, Puck Man; Cross -> Pac-Man; back to the list; quit
rc=$(run "$T" "0:0;40:$CROSS;42:0;150:$L3R3;152:0;160:$UP;162:0;164:$UP;166:0;170:$CROSS;172:0;$(SHELFQUIT_AT 200)" "20,120")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[games\] 5 archive(s): 4 arcade set(s) (3 complete, 4 checked now), 0 BIOS set(s), 1 not FBNeo.s' $T/root/logs/boot.log" "5 zips: 4 sets, 3 complete, 1 unknown"
expect "grep -q 'mslug: [0-9]* ROM(s) missing' $T/root/logs/boot.log" "Metal Slug without the Neo Geo BIOS: incomplete"
expect "grep -q 'loading .*/roms/pacman.zip' $T/root/logs/boot.log" "Cross started the first game (Pac-Man)"
expect "$CHECK $T/dump/flip00120.ppm 960 540 red >/dev/null" "the game picked on the shelf runs (its parent puckman.zip found)"
expect "grep -q 'last_rom=.*pacman.zip' $T/root/fbneo-ps5.ini" "the shelf remembers the last game"
expect "grep -q '^mslug	' $T/root/config/romcheck.txt && grep -q '^pacman	' $T/root/config/romcheck.txt" "the check is kept in config/romcheck.txt"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 30)" "")
expect "grep -q '(3 complete, 0 checked now)' $T/root/logs/boot.log" "second start: nothing checked again"
mkset neogeo
cp "$SETS/neogeo/neogeo.zip" "$T/root/roms/more/"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 30)" "")
expect "grep -q '6 archive(s): 4 arcade set(s) (4 complete, 1 checked now), 1 BIOS set(s)' $T/root/logs/boot.log" "neogeo.zip added (another folder): Metal Slug checked again, complete; the BIOS isn't a game"
nosan "$T"
fi

if want 4; then
echo "== 4. a set with a ROM missing: the log and the screen say which; Show incomplete sets lists it"
T=$(newroot t4)
if [ ! -d "$SETS/v-ponpoko-drop" ]; then
	mkdir -p "$SETS/v-ponpoko-drop"
	ASAN_OPTIONS=detect_leaks=0 $FAKE ponpoko "$SETS/v-ponpoko-drop" --drop 2 >/dev/null 2>&1
fi
cp "$SETS/v-ponpoko-drop/ponpoko.zip" "$T/root/roms/"
rc=$(MAXFLIPS=300 run "$T" "0:0;60:$CROSS;62:0" "40" "$T/root/roms/ponpoko.zip")
expect "grep -q 'ponpoko: 1 ROM(s) missing (ppokoj3.bin), looked in ponpoko.zip' $T/root/logs/boot.log" "the missing ROM is named in the log"
expect "grep -q 'could not start ponpoko.zip' $T/out.txt && [ -f $T/dump/flip00040.ppm ]" "a notification and a message on the screen"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 30)" "")
expect "grep -q '1 arcade set(s) (0 complete' $T/root/logs/boot.log && grep -q 'ponpoko: 1 ROM(s) missing, first ppokoj3.bin' $T/root/logs/boot.log" "the shelf's check finds it incomplete"
expect "! grep -q 'loading ' $T/root/logs/boot.log" "and doesn't offer it"
echo "show_incomplete=1" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;30:$CROSS;32:0;80:$CROSS;82:0;$(SHELFQUIT_AT 100)" "60")
expect "grep -q 'loading .*ponpoko.zip' $T/root/logs/boot.log && grep -q 'ROM(s) missing (ppokoj3.bin)' $T/root/logs/boot.log" "listed with the setting on; starting it names the ROM"
nosan "$T"
fi

if want 5; then
echo "== 5. DIP switches from the pause menu: kept per game, read back at the next start"
T=$(newroot t5)
addset pacman "$T/root/roms"
# pause menu: Resume, Save, Load, Slot, DIP switches (Down x4), Cross; first DIP (Coinage) Right; Circle; Circle (resume)
rc=$(run "$T" "0:0;60:$L3R3;62:0;70:$DOWN;72:0;76:$DOWN;78:0;82:$DOWN;84:0;88:$DOWN;90:0;96:$CROSS;98:0;110:$RIGHT;112:0;120:$CIRCLE;122:0;130:$CIRCLE;132:0;$(QUITAT 160)" "115" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '^Coinage=1C 2C$' $T/root/config/pacman.dip" "config/pacman.dip holds the changed switch (Coinage 1C 2C)"
expect "grep -q 'DIP switch 0 -> 2' $T/root/logs/boot.log" "logged"
expect "[ -f $T/dump/flip00115.ppm ]" "the DIP screen was shown"
rc=$(MAXFLIPS=100 run "$T" "0:0" "" "$T/root/roms/pacman.zip")
expect "grep -q 'DIP switches from .*pacman.dip: 1 set' $T/root/logs/boot.log" "read back at the next start"
nosan "$T"
fi

if want 6; then
echo "== 6. button layouts: custom (button 1 on Triangle), fighting (button 1 on Square), L2 / R2 as game buttons"
T=$(newroot t6)
addset ponpoko "$T/root/roms"
printf 'layout=3\nbtn_1=3\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;100:$CROSS;140:0;160:$TRIANGLE;200:0;$(QUITAT 220)" "130,190" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null" "custom: Cross no longer presses button 1"
expect "$CHECK $T/dump/flip00190.ppm 960 540 green >/dev/null" "custom: Triangle presses button 1"
T=$(newroot t6b)
addset ponpoko "$T/root/roms"
printf 'layout=2\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;100:$CROSS;140:0;160:$SQUARE;200:0;$(QUITAT 220)" "130,190" "$T/root/roms/ponpoko.zip")
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00190.ppm 960 540 green >/dev/null" "fighting layout: button 1 is Square"
# L2 and R2 as game buttons (no hot keys on them since 1.7): button 1 on R2, then on L2
T=$(newroot t6d)
addset ponpoko "$T/root/roms"
printf 'layout=3\nbtn_1=10\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;100:$CROSS;140:0;160:$R2;200:0;$(QUITAT 220)" "130,190" "$T/root/roms/ponpoko.zip")
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00190.ppm 960 540 green >/dev/null" "custom: button 1 on R2, R2 presses it"
T=$(newroot t6e)
addset ponpoko "$T/root/roms"
printf 'layout=3\nbtn_1=9\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;100:$CROSS;140:0;160:$L2;200:0;210:$L2UP;215:0;$(QUITAT 230)" "130,190" "$T/root/roms/ponpoko.zip")
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00190.ppm 960 540 green >/dev/null" "custom: button 1 on L2, L2 presses it"
expect "! grep -q 'save state' $T/root/logs/boot.log" "L2 + Up saves nothing (no hot key)"
# the Fighting (R1 R2) layout: button 1 on Square
T=$(newroot t6f)
addset ponpoko "$T/root/roms"
printf 'layout=4\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;100:$SQUARE;140:0;$(QUITAT 160)" "130" "$T/root/roms/ponpoko.zip")
expect "$CHECK $T/dump/flip00130.ppm 960 540 green >/dev/null" "Fighting (R1 R2): button 1 on Square"
nosan "$T"
# the settings screen: Button 1 row Right -> the layout becomes custom
T=$(newroot t6c)
addset ponpoko "$T/root/roms"
# Shader, then Down x12 to "Button 1" (Screen size, Aspect, TATE mode, Border, Smooth, Scanlines, FPS, Sound, Volume, High scores, Button
# layout, Button 1)
P="0:0;30:$TRIANGLE;32:0"; t=40
for i in $(seq 1 12); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$RIGHT;$((t + 2)):0;$((t + 10)):$CIRCLE;$((t + 12)):0;$(SHELFQUIT_AT $((t + 30)))"
rc=$(run "$T" "$P" "")
expect "grep -q '^layout=3$' $T/root/fbneo-ps5.ini && grep -q '^btn_1=1$' $T/root/fbneo-ps5.ini && grep -q '^btn_2=1$' $T/root/fbneo-ps5.ini" "the settings screen made a custom layout from the classic one (button 1: Cross -> Circle)"
expect "[ -z \"\$(ls $T/root/config/*.btn 2>/dev/null)\" ]" "from the shelf: the general layout, no game's file"
nosan "$T"
# 2.0 (fbneo-ps5#2): Auto gives a 6-button game Capcom's PlayStation layout, Fighting (R1 R2): heavy kick on R2, not L1
T=$(newroot t6g)
mkset sf2
addset sf2 "$T/root/roms"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/sf2.zip")
expect "grep -q 'buttons (general layout) Auto = Fighting (R1 R2): 1=Square 2=Triangle 3=R1 4=Cross 5=Circle 6=R2 coin=Touchpad start=OPTIONS' $T/root/logs/boot.log" "Auto, a 6-button game (Street Fighter II): punches Square Triangle R1, kicks Cross Circle R2"
expect "grep -q '\[emu\] running sf2 .* 6 button(s)' $T/root/logs/boot.log" "(the game has six buttons)"
printf 'layout=2\n' >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/sf2.zip")
expect "grep -q 'buttons (general layout) Fighting (6 buttons): 1=Square 2=Triangle 3=R1 4=Cross 5=Circle 6=L1 coin=Touchpad start=OPTIONS' $T/root/logs/boot.log" "Fighting (6 buttons) chosen: still there (heavy kick on L1)"
nosan "$T"
# 2.0 (fbneo-ps5#2): a button layout per game. Ponpoko: pause menu > Settings > Button 1 Right (Cross -> Circle), kept
# for Ponpoko only (config/ponpoko.btn); Pac-Man keeps the general layout; Ponpoko again: Circle presses button 1; its
# clone Ponpoko (Venture Line) without a file of its own: Ponpoko's; "Default button layout": back to the general one
T=$(newroot t6h)
addset ponpoko "$T/root/roms"
addset pacman "$T/root/roms"
if [ ! -d "$SETS/v-ponpokov" ]; then
	mkdir -p "$SETS/v-ponpokov"
	ASAN_OPTIONS=detect_leaks=0 $FAKE ponpokov "$SETS/v-ponpokov" --put ppoko1.bin=tests/data/pacman-test.6e >/dev/null 2>&1
fi
cp "$SETS/v-ponpokov/ponpokov.zip" "$T/root/roms/" # its own ROMs: the shared ones (and the colours) come from ponpoko.zip
# Ponpoko: before the change (Settings, Down x12: Button 1, Right), Cross presses button 1; after it, Circle does
rc=$(run "$T" "0:0;30:$CROSS;50:0;$(PAUSE_SETTINGS 60 12 $RIGHT);300:$CIRCLE;340:0;360:$CROSS;400:0;$(QUITAT 420)" "45,330,390" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "$CHECK $T/dump/flip00045.ppm 960 540 green >/dev/null" "Ponpoko, the general layout (Auto = Classic): Cross presses button 1"
expect "grep -q '^layout=3$' $T/root/config/ponpoko.btn && grep -q '^btn_1=1$' $T/root/config/ponpoko.btn && grep -q '^btn_2=1$' $T/root/config/ponpoko.btn" "changed in the game: config/ponpoko.btn holds Ponpoko's layout (custom, button 1 on Circle)"
expect "grep -q '^layout=0$' $T/root/fbneo-ps5.ini && grep -q '^btn_1=0$' $T/root/fbneo-ps5.ini" "the general layout (fbneo-ps5.ini) is unchanged"
expect "grep -q 'button layout for ponpoko only: Custom' $T/root/logs/boot.log" "logged"
expect "$CHECK $T/dump/flip00330.ppm 960 540 green >/dev/null && $CHECK $T/dump/flip00390.ppm 960 540 red >/dev/null" "at once: Circle presses button 1, Cross no longer does"
# another game: the general layout
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/pacman.zip")
expect "grep -q 'button layout: the general one' $T/root/logs/boot.log && grep -q 'buttons (general layout) Auto = Classic: 1=Cross' $T/root/logs/boot.log && [ ! -f $T/root/config/pacman.btn ]" "Pac-Man: the general layout"
# Ponpoko again: its own layout
rc=$(run "$T" "0:0;100:$CROSS;140:0;160:$CIRCLE;200:0;$(QUITAT 220)" "130,190" "$T/root/roms/ponpoko.zip")
expect "grep -q 'button layout of this game: .*/config/ponpoko.btn' $T/root/logs/boot.log && grep -q \"buttons (this game's layout) Custom: 1=Circle\" $T/root/logs/boot.log" "Ponpoko again: its own layout (logged)"
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00190.ppm 960 540 green >/dev/null" "Ponpoko again: Cross does nothing, Circle presses button 1"
# its clone, no file of its own: Ponpoko's
rc=$(run "$T" "0:0;100:$CROSS;140:0;160:$CIRCLE;200:0;$(QUITAT 220)" "130,190" "$T/root/roms/ponpokov.zip")
expect "grep -q 'running ponpokov' $T/root/logs/boot.log && grep -q 'button layout of the parent set: .*/config/ponpoko.btn' $T/root/logs/boot.log" "the clone (Ponpoko (Venture Line)) uses its parent's file"
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00190.ppm 960 540 green >/dev/null" "the clone: Circle presses button 1"
# the clone's "Default controls" (Default button layout up to 2.0; Settings, Down x27): the general layout for it,
# though its parent has one
rc=$(run "$T" "0:0;$(PAUSE_SETTINGS 30 27 $CROSS);300:$CROSS;340:0;$(QUITAT 360)" "330" "$T/root/roms/ponpokov.zip")
expect "grep -q '^layout=general$' $T/root/config/ponpokov.btn && grep -q 'ponpokov: back to the general button layout' $T/root/logs/boot.log" "the clone's Default button layout: config/ponpokov.btn says general"
expect "$CHECK $T/dump/flip00330.ppm 960 540 green >/dev/null" "the clone: Cross presses button 1 again"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpokov.zip")
expect "grep -q 'button layout: the general one (.*ponpokov.btn says so)' $T/root/logs/boot.log" "and keeps it at the next start"
# Ponpoko's "Default controls": its file removed, the general layout back
rc=$(run "$T" "0:0;$(PAUSE_SETTINGS 30 27 $CROSS);300:$CROSS;340:0;$(QUITAT 360)" "330" "$T/root/roms/ponpoko.zip")
expect "[ ! -f $T/root/config/ponpoko.btn ] && grep -q 'ponpoko: back to the general button layout (.*ponpoko.btn removed)' $T/root/logs/boot.log" "Default button layout in Ponpoko: config/ponpoko.btn removed"
expect "$CHECK $T/dump/flip00330.ppm 960 540 green >/dev/null" "Ponpoko: Cross presses button 1 again (the general layout)"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'button layout: the general one' $T/root/logs/boot.log" "and at the next start"
# a damaged file (no valid layout= line) is ignored: the general layout; one edited by hand with spaces is read
printf 'garbage\nlayout = x\nbtn_1=1\n' >"$T/root/config/ponpoko.btn"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'ponpoko.btn has no valid layout= line: ignored' $T/root/logs/boot.log && grep -q 'button layout: the general one' $T/root/logs/boot.log" "a damaged ponpoko.btn is ignored: the general layout"
printf 'layout = 3\nbtn_1 = 1\n' >"$T/root/config/ponpoko.btn"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q \"buttons (this game's layout) Custom: 1=Circle\" $T/root/logs/boot.log" "a ponpoko.btn edited by hand (spaces around =) is read"
nosan "$T"
fi

if want 7; then
echo "== 7. the sound stays fed and near the 60 ms target; a 57.55 Hz board is paced by the sound"
T=$(newroot t7)
addset pacman "$T/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 run "$T" "0:0;$(QUITAT 760)" "100" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
u2=$(grep -o 'audio queued .*underruns [0-9]*' "$T/root/logs/boot.log" | sed -n 2p | grep -o '[0-9]*$')
u3=$(grep -o 'audio queued .*underruns [0-9]*' "$T/root/logs/boot.log" | sed -n 3p | grep -o '[0-9]*$')
lat=$(grep -o 'audio queued [0-9]* ([0-9]* ms)' "$T/root/logs/boot.log" | sed -n 3p | grep -o '([0-9]*' | tr -d '(')
under=$(( ${u3:-999} - ${u2:-0} ))
expect "[ $under -le 2 ]" "audio underruns over 5 s of play: $under"
expect "[ ${lat:-0} -ge 15 ] && [ ${lat:-0} -le 130 ]" "audio latency ${lat:-?} ms"
nosan "$T"
T=$(newroot t7b)
mkset ddonpach
addset ddonpach "$T/root/roms"
start=$(date +%s.%N)
rc=$(run "$T" "0:0;$(QUITAT 300)" "" "$T/root/roms/ddonpach.zip")
end=$(date +%s.%N)
secs=$(python3 -c "print(round($end - $start, 2))")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'running ddonpach .*57.550 fps (paced by the sound)' $T/root/logs/boot.log" "DoDonPachi (57.55 Hz) is paced by the sound"
expect "python3 -c 'import sys; sys.exit(0 if 5.0 <= $secs <= 10.5 else 1)'" "300 frames took ${secs}s (~5.4 s at 57.55 fps)"
expect "grep -q 'the picture of the games paced by the sound is drawn on a thread of its own' $T/root/logs/boot.log && grep -q 'picture on its thread [0-9.]* ms a frame' $T/root/logs/boot.log" "2.3: a game paced by the sound draws its picture on a thread of its own (logged with its times)"
expect "! grep -q 'frame [0-9]* not drawn:' $T/root/logs/boot.log" "no frame left undrawn (the host tests: no skips unless asked)"
nosan "$T"
# 2.3: the picture's thread slower than a frame, faster than two (20 ms more each, FBNEO_HOST_PICTURE_DELAY_MS: its time
# checked below, between 17.4 and 34.8 ms; the host's flips, as the console's, wait only until their own vblank) with skips allowed
# (FBNEO_HOST_DRAW_SKIPS=1, as on the console): frames go undrawn while the sound is low, never two in a row, and the
# sound has fewer gaps than when the game waits for every picture
T=$(newroot t7c)
addset ddonpach "$T/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_PICTURE_DELAY_MS=20 FBNEO_HOST_DRAW_SKIPS=1 run "$T" "0:0;$(QUITAT 300)" "" "$T/root/roms/ddonpach.zip")
B=$T/root/logs/boot.log
o=$(grep -o 'frame [0-9]* not drawn' $B | grep -o '[0-9]*' | python3 -c "
import sys
f = [int(x) for x in sys.stdin.read().split()]
print('%d %s' % (len(f), 'apart' if all(b - a > 1 for a, b in zip(f, f[1:])) else 'TWO-IN-A-ROW'))")
expect "[ $rc = 0 ] && [ \"\${o% *}\" -gt 0 ] && [ \"\${o#* }\" = apart ] && grep -q 'frames not drawn in this game: [0-9]* (at most 1 in a row)' $B" "a slow picture: frames not drawn while the sound is low, never two in a row (the logged ones: $o; all of them: $(grep -o 'at most [0-9]* in a row' $B))"
T=$(newroot t7d)
addset ddonpach "$T/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_PICTURE_DELAY_MS=20 run "$T" "0:0;$(QUITAT 300)" "" "$T/root/roms/ddonpach.zip")
pt=$(grep -o 'picture on its thread [0-9.]* ms a frame' $T/root/logs/boot.log | tail -1 | grep -o '[0-9.]* ms' | tr -d ' ms')
expect "python3 -c 'import sys; sys.exit(0 if 17.4 < ${pt:-0} < 34.8 else 1)'" "the slow picture takes between one and two frames (${pt:-?} ms a picture)"
r1=$(grep -o 'silence refills [0-9]*' $B | tail -1 | grep -o '[0-9]*$')
r2=$(grep -o 'silence refills [0-9]*' $T/root/logs/boot.log | tail -1 | grep -o '[0-9]*$')
expect "[ $rc = 0 ] && ! grep -q 'frame [0-9]* not drawn:' $T/root/logs/boot.log && [ ${r1:-99} -lt ${r2:-0} ]" "without skips the game waits for each picture: sound gaps (silence refills) ${r2:-?}, against ${r1:-?} with skips"
nosan "$T"
# the decision on its own (make test-pacing), and the shaders' pool with the picture thread's limit (make test-crt-pool)
for b in test-pacing test-crt-pool; do
	if [ -x build/host/$b ]; then
		while IFS= read -r l; do
			case "$l" in
				*"  ok: "*) ok "$b: ${l#*ok: }" ;;
				*"  FAIL: "*) bad "$b: ${l#*FAIL: }" ;;
			esac
		done <<EOF
$(build/host/$b 2>&1)
EOF
	else
		echo "  (skipped: make $b first)"
	fi
done
fi

if want 8; then
echo "== 8. little video memory: 720p scan-out; memory busy at first: retries"
T=$(newroot t8)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_DIRECT_MAX_MIB=12 run "$T" "0:0;100:$CROSS;140:0;$(QUITAT 200)" "90,130" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'scan-out 1280x720' $T/root/logs/boot.log" "fell back to 1280x720"
expect "head -2 $T/dump/flip00090.ppm | grep -q '1280 720'" "the flips are 1280x720"
expect "$RECT $T/dump/flip00090.ppm $T/root/logs/boot.log red >/dev/null" "game picture in place (720p)"
expect "$CHECK $T/dump/flip00130.ppm 170 360 green >/dev/null && $CHECK $T/dump/flip00130.ppm 1110 360 green >/dev/null" "720p: the picture turns green to its edges"
T=$(newroot t8b)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_DIRECT_FAIL_FIRST=9 run "$T" "0:0;$(QUITAT 100)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'retrying (1)' $T/root/logs/boot.log && grep -q 'scan-out 1920x1080' $T/root/logs/boot.log" "retried, then got 1080p"
fi

if want 9; then
echo "== 9. FBNeoPS5.elf installs the app (packed eboot.bin and backgrounds unpacked), stays as the helper, repairs"
T=$(newroot t9)
APP=$T/homebrew/PPSA99924
inst() { # dir -> runs the installer; it stays running as the helper when the port is free
	FBNEO_PS5_ROOT=$1/root FBNEO_PS5_HOMEBREW=$1/homebrew FBNEO_PS5_APPMETA=$1/appmeta ASAN_OPTIONS=detect_leaks=0 timeout 60 "$INSTALLER" >>"$1/inst.txt" 2>&1
}
stop_helpers
inst "$T" &
expect "waitfor $T/root/logs/installer.log 'listening on 127.0.0.1'" "the installer stays running as the helper"
expect "cmp -s $APP/eboot.bin tests/fake-eboot.bin" "eboot.bin installed (unpacked from the payload)"
expect "cmp -s $APP/sce_sys/pic0.dds app/sce_sys/pic0.dds && cmp -s $APP/sce_sys/pic1.dds app/sce_sys/pic1.dds" "pic0.dds/pic1.dds unpacked"
expect "cmp -s $APP/sce_sys/icon0.png app/sce_sys/icon0.png && cmp -s $APP/sce_sys/param.json app/sce_sys/param.json" "icon0.png and param.json installed"
expect "cmp -s $APP/sce_module/libc.prx tests/fake-libc.prx" "sce_module/libc.prx installed"
expect "cmp -s $APP/NOTICES-GPU.txt build/app/NOTICES-GPU.txt" "GPU dependency notices installed with the app"
expect "grep -q '\"titleId\": \"PPSA99924\"' $APP/sce_sys/param.json && grep -q 'FBNeo PS5' $APP/sce_sys/param.json" "the title is PPSA99924, FBNeo PS5"
expect "grep -Fq 'FBNeo PS5 $VER installed. Open it from the FBNeo PS5 icon' $T/inst.txt" "install notification says to open the icon"
expect "! ls $APP/*.part $APP/sce_sys/*.part $APP/sce_module/*.part 2>/dev/null | grep -q ." "no .part files left"
inst "$T"
expect "grep -q 'is up to date' $T/root/logs/installer.log && ! grep -q 'wrote' $T/root/logs/installer.log" "sent again: nothing rewritten"
expect "grep -q 'a helper is already running' $T/root/logs/installer.log" "sent again: the second copy leaves the helper to the first"
echo broken >$APP/eboot.bin
inst "$T"
expect "cmp -s $APP/eboot.bin tests/fake-eboot.bin" "a damaged eboot.bin is put back"
META=$T/appmeta/PPSA99924
mkdir -p "$META" && echo old >"$META/icon0.png" && cp app/sce_sys/param.json "$META/"
inst "$T"
expect "cmp -s $META/pic0.dds app/sce_sys/pic0.dds && cmp -s $META/icon0.png app/sce_sys/icon0.png" "appmeta gets the background and the icon"
stop_helpers
expect "[ \$(find $T -path '*PPSA99009*' -o -path '*PPSA99010*' -o -path '*PPSA99011*' -o -path '*PPSA99203*' | wc -l) = 0 ]" "nothing written for Snes9x PS5, Mesen2 PS5, Genesis Plus GX PS5 or PS5SX2"
fi

if want 10; then
echo "== 10. covers: the flyer, the parent's flyer for a clone, a screenshot when there is no flyer, 404 remembered"
T=$(newroot t10)
REPO=FBNeo_-_Arcade_Games
mkdir -p "$T/srv/$REPO/Named_Boxarts" "$T/srv/$REPO/Named_Snaps" "$T/root/covers/FBNeo"
python3 - "$T/srv/$REPO" <<'PY'
import sys
from PIL import Image
r = sys.argv[1]
Image.new('RGB', (512, 700), (255, 0, 0)).save(r + '/Named_Boxarts/Puck Man (Japan, set 1).png')
Image.new('RGB', (512, 384), (0, 255, 0)).save(r + '/Named_Snaps/Ponpoko.png')
PY
addset pacman "$T/root/roms"
addset ponpoko "$T/root/roms"
mkset 1942
addset 1942 "$T/root/roms"
PORT=18090
(cd "$T/srv" && exec python3 -m http.server $PORT --bind 127.0.0.1 >/dev/null 2>&1) &
SRVPID=$!
sleep 1
# the shelf: 1942 under #; Down -> P: Pac-Man, Ponpoko, Puck Man
rc=$(OFFLINE= COVER_URL="http://127.0.0.1:$PORT/\${repo}/\${kind}/\${name}.png" FBNEO_HOST_REALTIME=1 run "$T" \
	"0:0;200:$DOWN;202:0;250:$RIGHT;252:0;300:$RIGHT;302:0;$(SHELFQUIT_AT 340)" "190,240,290,330")
kill $SRVPID 2>/dev/null
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "cmp -s '$T/root/covers/FBNeo/Puck Man (Japan, set 1).png' '$T/srv/$REPO/Named_Boxarts/Puck Man (Japan, set 1).png'" "Puck Man's flyer saved in covers/FBNeo"
expect "cmp -s '$T/root/covers/FBNeo/Pac-Man (Midway).png' '$T/srv/$REPO/Named_Boxarts/Puck Man (Japan, set 1).png'" "Pac-Man (a clone with no flyer) gets its parent's"
expect "cmp -s '$T/root/covers/FBNeo/Ponpoko.png' '$T/srv/$REPO/Named_Snaps/Ponpoko.png'" "Ponpoko (no flyer) gets its screenshot"
expect "ls $T/root/covers/FBNeo/ | grep -q '^1942.*\.missing$'" "1942: nothing on the server, remembered (.missing)"
expect "$CHECK $T/dump/flip00240.ppm 960 420 255 0 0 >/dev/null" "Pac-Man shows the red flyer"
expect "$CHECK $T/dump/flip00290.ppm 960 420 0 255 0 >/dev/null" "Ponpoko shows the green screenshot"
# 2.0 (genplusgxPS5 issue #4): the card of a game with no cover (1942) shows an arcade panel, top right -- a light grey
# plate, a stick (ball top, shaft) and six round buttons --, no longer the SNES pad's four coloured buttons (red,
# yellow, green, blue: sampled where they were)
P=$T/dump/flip00190.ppm
expect "! $CHECK $P 1201 227 225 60 70 40 >/dev/null && ! $CHECK $P 1238 195 240 200 60 40 >/dev/null && ! $CHECK $P 1275 227 70 180 90 40 >/dev/null && ! $CHECK $P 1238 258 70 110 230 40 >/dev/null" "the no-cover card no longer shows the SNES pad's four coloured buttons"
expect "$CHECK $P 1124 207 36 36 44 12 >/dev/null && $CHECK $P 1124 227 60 60 72 12 >/dev/null && $CHECK $P 1182 212 52 52 64 12 >/dev/null && $CHECK $P 1266 244 52 52 64 12 >/dev/null && $CHECK $P 1238 195 198 198 208 16 >/dev/null && $CHECK $P 1238 258 198 198 208 16 >/dev/null" "it shows the arcade panel: the stick's ball and shaft, the buttons, the grey plate"
nosan "$T"
# a title of four lines starts below the panel: no letter (white) over it
T=$(newroot t10long)
mkset ssideki2
addset ssideki2 "$T/root/roms"
printf 'covers_download=0\nlast_rom=%s\n' "$T/root/roms/ssideki2.zip" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 70)" "60")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "python3 - $T/dump/flip00060.ppm <<'PY'
import sys
from PIL import Image
a = Image.open(sys.argv[1]).convert('RGB')
# the card's title (Super Sidekicks 2 - The World Championship / Tokuten Ou 2 - Real Fight Football: four lines) is shown
title = sum(1 for y in range(300, 560) for x in range(600, 1320) if min(a.getpixel((x, y))) >= 225)
white = sum(1 for y in range(186, 266) for x in range(1082, 1310) if min(a.getpixel((x, y))) >= 225)
sys.exit(0 if white == 0 and title > 2000 else 1)
PY" "a long title is drawn below the arcade panel, not over it"
nosan "$T"
fi

if want 11; then
echo "== 11. the shelf's tabs: a letter at a time (Up / Down), makers with L3 / R3 (L2 / R2 up to 2.0); settings hide the clones"
T=$(newroot t11)
addset pacman "$T/root/roms"
addset ponpoko "$T/root/roms"
mkset 1942
addset 1942 "$T/root/roms"
# letters: # (1942), P (Pac-Man, Ponpoko, Puck Man); makers: All games, Capcom (1942), Classics (the rest)
rc=$(run "$T" "0:0;30:$DOWN;32:0;40:$UP;42:0;50:$R3;52:0;60:$R3;62:0;80:$CROSS;82:0;$(QUITAT 180)" "25,35,75,170")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[shelf\] tab Internal, All games, P: 3 game(s)' $T/root/logs/boot.log && grep -q '\[shelf\] tab Internal, All games, #: 1 game(s)' $T/root/logs/boot.log" "Down: the P games (3), Up: back to # (1942)"
expect "grep -q '\[shelf\] tab Internal, Capcom, #: 1 game(s)' $T/root/logs/boot.log && grep -q '\[shelf\] tab Internal, Classics, P: 3 game(s)' $T/root/logs/boot.log" "R3: Capcom (its # tab), R3: Classics (no # game there: on to P)"
expect "grep -q 'loading .*pacman.zip' $T/root/logs/boot.log" "the first game of the tab was started"
expect "grep -q 'shelf_family=11' $T/root/fbneo-ps5.ini && grep -q 'shelf_letter=P' $T/root/fbneo-ps5.ini" "the maker and the letter are remembered"
echo "show_clones=0" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;30:$CROSS;32:0;$(QUITAT 100)" "")
expect "grep -q 'loading .*ponpoko.zip' $T/root/logs/boot.log" "clones hidden: Pac-Man is gone from P, Ponpoko comes first"
nosan "$T"
fi

if want 12; then
echo "== 12. CRT shaders: CRT Easymode style by default, every shader draws a vertical and a horizontal game"
SHADERS=("Off" "CRT Easymode style" "crt-lottes" "crt-lottes-fast" "crt-1tap" "crt-2tap" "crt-hyllian-fast" "crt-nobody" "newpixie-mini" "crt-blurPi-sharp" "crt-blurPi-soft" "monoCRT" "ScaleFX + rAA + AA style")
T=$(newroot t12)
rm -f "$T/root/fbneo-ps5.ini" # a first start: no settings file yet
addset ponpoko "$T/root/roms"
rc=$(run "$T" "0:0;100:$CROSS;140:0;$(QUITAT 160)" "90,130" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'shader CRT Easymode style' $T/root/logs/boot.log" "a first start draws the game through CRT Easymode style"
expect "python3 - $T/dump/flip00090.ppm <<'PY'
import sys
d = open(sys.argv[1], 'rb').read().split(b'\n', 3)
w, h = map(int, d[1].split()); px = d[3]
R = lambda x, y: px[(y * w + x) * 3]
col = [R(960, y) for y in range(400, 460)]
row = [R(x, 540) for x in range(900, 960)]
sys.exit(0 if max(col) > 150 and min(col) < 0.9 * max(col) and len(set(row)) > 1 else 1)  # bright red: a shallow dip
PY" "scanlines and a phosphor mask on the red picture"
expect "grep -q 'shader [0-9.]* ms' $T/root/logs/boot.log" "the shader's drawing time is logged"
nosan "$T"
for s in $(seq 1 12); do
	for g in ponpoko pacman; do
		T=$(newroot t12s$s$g)
		echo "shader=$s" >>"$T/root/fbneo-ps5.ini"
		addset $g "$T/root/roms"
		rc=$(run "$T" "0:0;$(QUITAT 100)" "90" "$T/root/roms/$g.zip")
		expect "[ $rc = 0 ] && grep -q 'shader ${SHADERS[$s]})' $T/root/logs/boot.log && python3 -c \"import sys; d=open('$T/dump/flip00090.ppm','rb').read().split(b'\\n',3); w=int(d[1].split()[0]); p=d[3]; sys.exit(0 if max(p[(y*w+960)*3] for y in range(500,580)) > 60 else 1)\" && ! grep -q 'runtime error\|AddressSanitizer' $T/out.txt" "${SHADERS[$s]} draws $g (no sanitizer reports)"
	done
done
fi

if want 13; then
echo "== 13. settings from the shelf (Triangle); R2 and L2 + R2 do nothing (no fast forward, no rewind); the pause menu saves a state and presses Service"
T=$(newroot t13)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 run "$T" "0:0;30:$TRIANGLE;32:0;36:$DOWN;38:0;40:$RIGHT;42:0;50:$CIRCLE;52:0;70:$CROSS;72:0;150:$R2;250:0;300:$L2R2;340:0;360:$L3R3;362:0;370:$DOWN;372:0;380:$CROSS;382:0;400:$CIRCLE;402:0;420:$L3R3;422:0;428:$DOWN;430:0;434:$DOWN;436:0;440:$DOWN;442:0;446:$DOWN;448:0;452:$DOWN;454:0;458:$DOWN;460:0;466:$CROSS;468:0;$(QUITAT 500)" "45")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '^scale=1$' $T/root/fbneo-ps5.ini" "the settings screen changed the screen size"
expect "! grep -qi 'fast forward' $T/root/logs/boot.log && ! grep -q '^ff_speed' $T/root/fbneo-ps5.ini" "R2 held: no fast forward (gone, setting too)"
expect "! grep -qi 'rewind' $T/root/logs/boot.log && ! grep -qi 'rewind' $T/root/fbneo-ps5.ini" "no rewind: L2 + R2 does nothing, and the setting is gone"
expect "[ -f '$T/root/states/ponpoko.state1' ]" "the pause menu's Save state wrote slot 1"
expect "grep -q 'service button (pause menu)' $T/root/logs/boot.log" "the pause menu's Service button (it replaced L2 + OPTIONS)"
nosan "$T"
fi

if want 14; then
echo "== 14. the pad is shared with the system (handle 0x809b0081, as on the console)"
T=$(newroot t14)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_PAD_SHARED=1 FBNEO_HOST_REALTIME=1 run "$T" "0:0;100:$CROSS;140:0;$(QUITAT 300)" "130" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'using 809b0081 (shared with the system)' $T/root/logs/boot.log" "the system's handle is used"
expect "$CHECK $T/dump/flip00130.ppm 960 540 green >/dev/null" "its buttons reach the game (Cross -> green)"
fi

if want 15; then
echo "== 15. the app asks the helper to let it out of the sandbox"
stop_helpers
T=$(newroot t15)
addset ponpoko "$T/root/roms"
QUIT=$(QUITAT 30)
FBNEO_PS5_ROOT=$T/hroot ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper.txt" 2>&1 &
waitfor "$T/hroot/logs/helper.log" "listening" || sleep 1
rc=$(run "$T" "$QUIT" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'FBNeo helper (port [0-9]*): ret 0' $T/root/logs/boot.log" "the helper said yes"
expect "grep -q 'jailbreak: FBNeo helper' $T/root/logs/boot.log" "logged before /data was open, written to boot.log"
expect "grep -q 'letting it out' $T/hroot/logs/helper.log" "the helper let the app's process out"
stop_helpers
T=$(newroot t15b)
addset ponpoko "$T/root/roms"
FBNEO_HOST_JB_TITLE=PPSA99011 FBNEO_PS5_ROOT=$T/hroot ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper.txt" 2>&1 &
waitfor "$T/hroot/logs/helper.log" "listening" || sleep 1
rc=$(run "$T" "$QUIT" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'title PPSA99011 is not FBNeo PS5' $T/hroot/logs/helper.log" "the helper lets out no other title (not even Genesis Plus GX PS5)"
stop_helpers

echo "== 16. no helper running: the app hands its own helper to the ELF loader, then asks it"
T=$(newroot t16)
addset ponpoko "$T/root/roms"
python3 - "$FBNEO_ELFLDR_PORT" "$T" <<'PY' &
import os, socket, subprocess, sys
port, t = int(sys.argv[1]), sys.argv[2]
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', port)); s.listen(1); s.settimeout(60)
c, _ = s.accept()
data = b''
while True:
    d = c.recv(65536)
    if not d: break
    data += d
path = t + '/received.elf'
open(path, 'wb').write(data); os.chmod(path, 0o755)
env = dict(os.environ, FBNEO_PS5_ROOT=t + '/hroot', ASAN_OPTIONS='detect_leaks=0')
p = subprocess.Popen(['timeout', '30', path], env=env, stdout=open(t + '/helper.txt', 'w'), stderr=subprocess.STDOUT)
open(t + '/helper.pid', 'w').write(str(p.pid))
PY
LPID=$!
sleep 0.5
rc=$(run "$T" "$QUIT" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "cmp -s $T/received.elf $HELPER" "the ELF loader got the helper built into the app"
expect "grep -q 'jailbreak: FBNeo helper (started by the app)' $T/root/logs/boot.log" "then the helper it started let it out"
wait $LPID 2>/dev/null
stop_helpers
fi

if want 17; then
echo "== 17. no /data even so: the screen says what to do; the screen busy at first: retries"
T=$(newroot t17)
rm -rf "$T/root" && echo "not a folder" >"$T/root"
rc=$(run "$T" "0:0;30:$CROSS;32:0" "20")
expect "[ $rc = 2 ]" "exit code 2 (got $rc)"
expect "grep -q 'no access to /data' $T/out.txt" "logged: no access to /data"
expect "[ -f $T/dump/flip00020.ppm ]" "a message was on the screen"
T=$(newroot t17b)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_VIDEO_BUSY=3 run "$T" "$(QUITAT 30)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "[ \$(grep -c 'sceVideoOutOpen -> .*80290009' $T/root/logs/boot.log) = 3 ] && grep -q 'scan-out 1920x1080' $T/root/logs/boot.log" "VideoOut busy three times, then opened"
fi

if want 18; then
echo "== 18. covers in the background: the helper downloads them while the shelf runs; an older helper: the prefetch"
stop_helpers
T=$(newroot t18)
SRV=$T/srv/FBNeo_-_Arcade_Games/Named_Boxarts; mkdir -p "$SRV" "$T/root/covers"
python3 -c "from PIL import Image; Image.new('RGB',(512,700),(255,0,0)).save('$SRV/Ponpoko.png')"
addset ponpoko "$T/root/roms"
PORT=18091
# the server answers after 2 s, so the shelf shows the card first, then the cover
SERVER_DELAY=2 python3 tests/https_server.py "$T/srv" $PORT >/dev/null 2>&1 &
SRVPID=$!
FBNEO_PS5_ROOT=$T/root ASAN_OPTIONS=detect_leaks=0 timeout 120 "$HELPER" >"$T/helper.txt" 2>&1 &
waitfor "$T/root/logs/helper.log" "listening" || sleep 1
URL="http://127.0.0.1:$PORT/\${repo}/\${kind}/\${name}.png"
start=$(date +%s)
rc=$(OFFLINE= COVER_URL="$URL" FBNEO_HOST_REALTIME=1 run "$T" "0:0;$(SHELFQUIT_AT 300)" "20,280")
secs=$(( $(date +%s) - start ))
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q 'the helper downloads the covers while the app runs: nothing to wait for' $T/root/logs/boot.log && ! grep -q 'restarting' $T/root/logs/boot*.log" "the app starts at once: no download before /data, no restart"
expect "grep -q '^FBNeo/Ponpoko.png	' $T/root/covers/wanted.txt" "the missing cover goes to covers/wanted.txt"
expect "grep -q 'FBNeo/Ponpoko.png -> 200' $T/root/logs/helper.log && cmp -s '$T/root/covers/FBNeo/Ponpoko.png' '$SRV/Ponpoko.png'" "the helper downloaded it into covers/FBNeo"
expect "! $CHECK $T/dump/flip00020.ppm 960 420 255 0 0 >/dev/null 2>&1 && $CHECK $T/dump/flip00280.ppm 960 420 255 0 0 >/dev/null" "the shelf showed its card, then the cover once it landed"
expect "grep -q '^0 1 idle' $T/root/covers/progress.txt" "covers/progress.txt: nothing left, 1 fetched"
kill $SRVPID 2>/dev/null
stop_helpers
# an older helper (1.0's protocol: the list without "covers: background"): the prefetch before /data, as before
T=$(newroot t18b)
mkdir -p "$T/srv/FBNeo_-_Arcade_Games/Named_Boxarts" "$T/root/covers"
cp "$SRV/Ponpoko.png" "$T/srv/FBNeo_-_Arcade_Games/Named_Boxarts/"
addset ponpoko "$T/root/roms"
(cd "$T/srv" && exec python3 -m http.server $PORT --bind 127.0.0.1 >/dev/null 2>&1) &
SRVPID=$!
printf 'FBNeo/Ponpoko.png\thttp://127.0.0.1:%s/FBNeo_-_Arcade_Games/Named_Boxarts/Ponpoko.png\n' $PORT >"$T/wanted.txt"
python3 - "$FBNEO_HELPER_PORT" "$T/wanted.txt" <<'PY' &
import socket, struct, sys, time
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
s.bind(('127.0.0.1', int(sys.argv[1]))); s.listen(4); s.settimeout(60)
text = open(sys.argv[2], 'rb').read()
end = time.time() + 60
while time.time() < end:
    try:
        c, _ = s.accept()
    except OSError:
        break
    req = b''
    while len(req) < 0xA10:
        d = c.recv(0xA10 - len(req))
        if not d: break
        req += d
    if len(req) == 0xA10:
        magic, cmd, pid, ret = struct.unpack_from('<IiiI', req, 0)
        out = bytearray(req)
        if cmd == 6:
            struct.pack_into('<i', out, 12, len(text)); c.sendall(bytes(out) + text)
        elif cmd == 5:
            struct.pack_into('<i', out, 12, 0); out[16:18] = b'ok'; c.sendall(bytes(out))
    c.close()
PY
OLDPID=$!
sleep 0.5
rc=$(OFFLINE= COVER_URL="http://127.0.0.1:$PORT/\${repo}/\${kind}/\${name}.png" run "$T" "0:0;$(SHELFQUIT_AT 30)" "")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[prefetch\] 1 of 1 fetched' $T/root/logs/boot.log && cmp -s '$T/root/covers/FBNeo/Ponpoko.png' '$SRV/Ponpoko.png'" "an older helper: the cover is prefetched before /data and saved"
kill $OLDPID $SRVPID 2>/dev/null
stop_helpers
fi

if want 19; then
echo "== 19. the helper: unknown titles refused, a slow client can't block it, wanted.txt must be a plain file"
stop_helpers
T=$(newroot t19)
addset ponpoko "$T/root/roms"
FBNEO_HOST_JB_TITLE= FBNEO_PS5_ROOT=$T/hroot ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper.txt" 2>&1 &
waitfor "$T/hroot/logs/helper.log" "listening" || sleep 1
rc=$(run "$T" "$(QUITAT 30)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'title unknown: not FBNeo PS5' $T/hroot/logs/helper.log && ! grep -q 'letting it out' $T/hroot/logs/helper.log" "a process of unknown title is refused (fail closed)"
stop_helpers
T=$(newroot t19b)
addset ponpoko "$T/root/roms"
FBNEO_PS5_ROOT=$T/hroot ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper.txt" 2>&1 &
waitfor "$T/hroot/logs/helper.log" "listening" || sleep 1
python3 - "$FBNEO_HELPER_PORT" <<'PY' &
import socket, sys, time
s = socket.create_connection(('127.0.0.1', int(sys.argv[1])))
try:
    for i in range(20):
        s.send(b'x'); time.sleep(1)
except OSError:
    pass
PY
DRIP=$!
sleep 0.5
start=$(date +%s)
rc=$(run "$T" "$(QUITAT 30)" "" "$T/root/roms/ponpoko.zip")
secs=$(( $(date +%s) - start ))
expect "grep -q 'FBNeo helper (port [0-9]*): ret 0' $T/root/logs/boot.log" "with a slow client connected, the app is still let out"
expect "[ $secs -lt 20 ]" "and without waiting for the slow client (${secs}s)"
kill $DRIP 2>/dev/null
stop_helpers
T=$(newroot t19c)
mkdir -p "$T/hroot/covers"
echo "secret" >"$T/secret.txt"
ln -s "$T/secret.txt" "$T/hroot/covers/wanted.txt"
FBNEO_PS5_ROOT=$T/hroot ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper.txt" 2>&1 &
waitfor "$T/hroot/logs/helper.log" "listening" || sleep 1
python3 - "$FBNEO_HELPER_PORT" "$T/answer.bin" <<'PY'
import socket, struct, sys
s = socket.create_connection(('127.0.0.1', int(sys.argv[1])))
req = bytearray(0xA10)
struct.pack_into('<IiI', req, 0, 0xDEADBEEF, 6, 1234)
s.sendall(req)
data = b''
while True:
    d = s.recv(65536)
    if not d: break
    data += d
open(sys.argv[2], 'wb').write(data)
PY
expect "grep -q 'wanted-covers list, 0 bytes' $T/hroot/logs/helper.log && ! grep -q secret $T/answer.bin" "a wanted.txt that is a symbolic link is not followed"
stop_helpers
fi

if want 20; then
echo "== 20. debug logs off: nothing written (app and helper), earlier logs kept; the setting switches them at once"
T=$(newroot t20)
addset ponpoko "$T/root/roms"
echo "debug_logs=0" >>"$T/root/fbneo-ps5.ini"
mkdir -p "$T/root/logs" && echo "OLD RUN" >"$T/root/logs/boot.log"
rc=$(run "$T" "0:0;$(QUITAT 100)" "90" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "$CHECK $T/dump/flip00090.ppm 960 540 red >/dev/null" "the game runs"
expect "[ \"\$(cat $T/root/logs/boot.log)\" = 'OLD RUN' ] && [ ! -e $T/root/logs/boot.prev.log ]" "the earlier boot.log is kept as it was, nothing new written"
expect "! grep -q '\[burn\]' $T/out.txt" "nothing on stdout either (not even the core's lines)"
nosan "$T"
# the default (1.9.1): no debug_logs key and no test override -> nothing written (app and helper), the settings file says 0
T=$(newroot t20z)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_LOGS_DEFAULT= run "$T" "0:0;$(QUITAT 100)" "90" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && $CHECK $T/dump/flip00090.ppm 960 540 red >/dev/null" "no setting: the game runs"
expect "[ ! -e $T/root/logs/boot.log ] && ! grep -q '\[burn\]\|\[boot\]' $T/out.txt" "debug logs off by default: no boot.log, nothing on stdout"
expect "grep -q '^debug_logs=0' $T/root/fbneo-ps5.ini" "the default settings file has debug_logs=0"
nosan "$T"
stop_helpers
T=$(newroot t20y)
addset ponpoko "$T/root/roms"
mkdir -p "$T/hroot2"
FBNEO_LOGS_DEFAULT= FBNEO_PS5_ROOT=$T/hroot2 ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper0.txt" 2>&1 &
sleep 1.5
rc=$(run "$T" "$(QUITAT 30)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'FBNeo helper (port [0-9]*): ret 0' $T/root/logs/boot.log && [ ! -e $T/hroot2/logs/helper.log ] && ! grep -q 'helper\]' $T/helper0.txt" "no setting: the helper lets the app out and writes no log either"
stop_helpers
# Settings (Triangle) -> Debug logs (Up three times from Shader: Back, Updates, then Debug logs) -> Off
T=$(newroot t20b)
addset ponpoko "$T/root/roms"
rc=$(run "$T" "0:0;30:$TRIANGLE;32:0;50:$UP;52:0;60:$UP;62:0;65:$UP;67:0;70:$CROSS;72:0;90:$CIRCLE;92:0;$(SHELFQUIT_AT 120)" "")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '^debug_logs=0' $T/root/fbneo-ps5.ini" "Debug logs Off saved"
expect "tail -1 $T/root/logs/boot.log | grep -q 'debug logs turned off'" "the last line of boot.log says the logs were turned off"
nosan "$T"
stop_helpers
# 2.2: a run started with the logs off, turned on in Settings: its own boot.log (the old run's kept as boot.prev.log),
# its first line naming the version (on the console, 2.2's lines were added under an older version's run)
T=$(newroot t20c)
addset ponpoko "$T/root/roms"
echo "debug_logs=0" >>"$T/root/fbneo-ps5.ini"
mkdir -p "$T/root/logs" && echo "OLD RUN" >"$T/root/logs/boot.log"
rc=$(run "$T" "0:0;30:$TRIANGLE;32:0;50:$UP;52:0;60:$UP;62:0;65:$UP;67:0;70:$CROSS;72:0;90:$CIRCLE;92:0;$(SHELFQUIT_AT 120)" "")
expect "[ $rc = 0 ] && grep -q '^debug_logs=1' $T/root/fbneo-ps5.ini" "Debug logs On saved (got $rc)"
expect "head -1 $T/root/logs/boot.log | grep -q 'debug logs turned on (FBNeo PS5 $(sed -n 's/^VERSION *?= *//p' Makefile), built .*, pid [0-9]*)'" "boot.log starts with the line turning them on, naming the version"
expect "! grep -q 'OLD RUN' $T/root/logs/boot.log && [ \"\$(cat $T/root/logs/boot.prev.log)\" = 'OLD RUN' ]" "the old run's boot.log kept as boot.prev.log, not added to"
expect "grep -q '\[boot\] leaving' $T/root/logs/boot.log" "what follows is written to it"
nosan "$T"
# then Off and On again in the same run: the same file, added to (not started again)
T=$(newroot t20e)
addset ponpoko "$T/root/roms"
echo "debug_logs=0" >>"$T/root/fbneo-ps5.ini"
mkdir -p "$T/root/logs" && echo "OLD RUN" >"$T/root/logs/boot.log"
DL="50:$UP;52:0;60:$UP;62:0;65:$UP;67:0"
rc=$(run "$T" "0:0;30:$TRIANGLE;32:0;$DL;70:$CROSS;72:0;80:$CROSS;82:0;90:$CROSS;92:0;100:$CIRCLE;102:0;$(SHELFQUIT_AT 130)" "")
expect "[ $rc = 0 ] && grep -q '^debug_logs=1' $T/root/fbneo-ps5.ini" "On, Off, On saved as On (got $rc)"
expect "[ \"\$(grep -c 'debug logs turned on' $T/root/logs/boot.log)\" = 2 ] && grep -q 'debug logs turned off' $T/root/logs/boot.log && head -1 $T/root/logs/boot.log | grep -q 'debug logs turned on'" "both On lines and the Off line in one file"
expect "[ \"\$(cat $T/root/logs/boot.prev.log)\" = 'OLD RUN' ]" "boot.prev.log is still the old run (rotated once)"
nosan "$T"
stop_helpers
T=$(newroot t20d)
addset ponpoko "$T/root/roms"
mkdir -p "$T/hroot" && echo "debug_logs=0" >"$T/hroot/fbneo-ps5.ini"
FBNEO_PS5_ROOT=$T/hroot ASAN_OPTIONS=detect_leaks=0 timeout 60 "$HELPER" >"$T/helper.txt" 2>&1 &
sleep 1.5
rc=$(run "$T" "$(QUITAT 30)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'FBNeo helper (port [0-9]*): ret 0' $T/root/logs/boot.log" "the helper still lets the app out"
expect "[ ! -e $T/hroot/logs/helper.log ] && ! grep -q 'helper\]' $T/helper.txt" "with debug logs off the helper writes no log"
stop_helpers
fi

if want 21; then
echo "== 21. the core across the boards: start, 120 frames, save a state, load it back (same picture), exit -- under ASan"
# one set per kind of hardware, stand-in ROMs (the CPUs run whatever the pattern decodes to). Left out: the drivers
# that garbage code upsets on its own (Psikyo SH-2: daraku jumps to an address with no handler; 1942: its state
# misses something only garbage code touches) -- with real ROMs they run as in FBNeo.
GAMES="sf2 sfa3 sfiii mslug kof98 aof dkong galaga ddonpach batsugun altbeast outrun tmnt ssriders raiden2 gunbird
	dariusg orlegend mk nbajam rtype bublbobl gaiden ninjakd2 bombjack pbobblen"
for g in $GAMES; do
	mkset $g
	o=$("$HEADLESS" run "$SETS/$g" $g 120 --state 2>"$WORK/h21-$g.err"); rc=$?
	expect "[ $rc = 0 ] && echo '$o' | grep -q 'state replay same' && ! grep -q 'AddressSanitizer\|runtime error' $WORK/h21-$g.err" "$g: $(echo "$o" | head -1 | cut -c1-60)"
done
# Cabal and Cobra Command build their palette only when the frontend asks (FBNeo's frontends do, after starting a driver): without
# that its screen stayed black. RAM filled with 0x5a, one frame: the picture has colours.
for g in cabal cobracom; do
	mkset $g
	o=$("$HEADLESS" palette "$SETS/$g" $g 2>"$WORK/h21-$g.err"); rc=$?
	lit=$(echo "$o" | sed -n 's/.* lit \([0-9]*\).*/\1/p')
	expect "[ $rc = 0 ] && [ \"\${lit:-0}\" -gt 0 ]" "$g: the palette is made at start (${lit:-0} pixels lit, 0 = black screen)"
done
# CPS-3 (the heaviest state): a frame and a save state, timed
mkset sfiii3
o=$("$HEADLESS" bench "$SETS/sfiii3" sfiii3 60 2>"$WORK/h21-bench.err"); rc=$?
expect "[ $rc = 0 ] && echo \"$o\" | grep -q 'save state'" "sfiii3: $(echo "$o" | tail -1)"
# the DIP switches are in the driver before it starts (the Neo Geo loads the BIOS they name as it starts)
for g in mslug cabal; do
	mkset $g
	o=$("$HEADLESS" dipstart "$SETS/$g" $g 2>"$WORK/h21-dip-$g.err"); rc=$?
	expect "[ $rc = 0 ] && echo '$o' | grep -q 'dips at start: defaults'" "$g: $(echo "$o" | tail -1)"
done
# every arcade driver's sets are listed, and the console drivers aren't
n=$("$HEADLESS" list 2>/dev/null | wc -l)
expect "[ $n -gt 8000 ]" "$n arcade drivers"
expect "! $HEADLESS list 2>/dev/null | cut -f6 | grep -qx 'Neo Geo CD\|Sega Mega Drive\|NES\|SNES'" "no console driver among them"
fi

if want 22; then
echo "== 22. NVRAM, hiscores and the version: written when they change, read at the next start"
T=$(newroot t22)
addset ponpoko "$T/root/roms"
rc=$(run "$T" "0:0;$(QUITAT 100)" "" "$T/root/roms/ponpoko.zip")
expect "grep -q 'FBNeo PS5 $VER, FBNeo 1.0.0.3' $T/root/logs/boot.log" "boot.log names the versions ($VER, FBNeo 1.0.0.3)"
expect "! ls $T/root/saves/*.part 2>/dev/null | grep -q ." "no .part files left in saves/"
mkset mk
rm -f /tmp/fbneo-headless/mk.nvram
o=$(TMPDIR=$WORK "$HEADLESS" nvram "$SETS/mk" mk 2>"$WORK/h22.err"); rc=$?
expect "[ $rc = 0 ] && echo '$o' | grep -q 'read back: same'" "Mortal Kombat's NVRAM: written when it changed, read back at the next start ($(echo $o | tr '\n' ' '))"
expect "[ -s $WORK/fbneo-headless/mk.nvram ] && ! ls $WORK/fbneo-headless/*.part 2>/dev/null | grep -q ." "saves/mk.nvram written (no .part left)"
expect "! grep -q 'AddressSanitizer' $WORK/h22.err" "no sanitizer reports"
# 2.3: in the app, the periodic save (every 5 s when the NVRAM changed; here at frame 100, FBNEO_HOST_NVRAM_FILL) writes
# the file on a thread of its own (the game goes on); the end of the game writes what changed since, after it
T=$(newroot t22n)
addset mk "$T/root/roms"
rc=$(FBNEO_HOST_NVRAM_FILL="100:90" run "$T" "0:0;$(QUITAT 420)" "" "$T/root/roms/mk.zip")
B=$T/root/logs/boot.log
n1=$(grep -n 'NVRAM -> .*/saves/mk.nvram ([0-9]* bytes): ok' $B | head -1 | cut -d: -f1)
n2=$(grep -n '\[emu\] inputs the game got' $B | head -1 | cut -d: -f1)
expect "[ $rc = 0 ] && [ -n '$n1' ] && [ -n '$n2' ] && [ ${n1:-0} -lt ${n2:-0} ] && [ -s $T/root/saves/mk.nvram ] && ! ls $T/root/saves/*.part 2>/dev/null | grep -q ." "the periodic NVRAM save while the game runs (line ${n1:-none}, before the game's end at ${n2:-none}), no .part left"
expect "grep -q 'slowest frame [0-9.]* ms (core [0-9.]* ms), silence refills [0-9]* ([0-9]* ms)' $B" "the periodic log line has the slowest frame and the silence refills"
fi

if want 23; then
echo "== 23. the audit's fixes: merged sets, clones of a hidden parent, the check's version, DIP names, oversized ROMs"
T=$(newroot t23)
# a merged set: Pac-Man's ROMs inside puckman.zip, no pacman.zip
python3 - "$SETS/pacman/pacman.zip" "$SETS/pacman/puckman.zip" "$T/root/roms/puckman.zip" <<'PY'
import sys, zipfile
names = set()
with zipfile.ZipFile(sys.argv[3], "w") as out:
    for src in sys.argv[1:3]:
        with zipfile.ZipFile(src) as z:
            for n in z.namelist():
                if n not in names:
                    names.add(n)
                    out.writestr(n, z.read(n))
PY
rc=$(run "$T" "0:0;40:$CROSS;42:0;$(QUITAT 150)" "120")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[games\] 1 archive(s): 2 arcade set(s) (2 complete, 1 checked now), 0 BIOS set(s), 0 not FBNeo.s; 1 clone(s) in a parent.s archive' $T/root/logs/boot.log" "Pac-Man found inside puckman.zip (a merged set); clones that only match by name aren't listed"
expect "grep -q 'loading .*/roms/puckman.zip#pacman' $T/root/logs/boot.log" "Cross started the clone from its parent's zip"
expect "$CHECK $T/dump/flip00120.ppm 960 540 red >/dev/null" "the merged clone runs (its own program, red)"
expect "head -1 $T/root/config/romcheck.txt | grep -q '^# FBNeo 1.0.0.3, [0-9]* drivers$'" "romcheck.txt names the FBNeo that checked the sets"
sed -i '1s/.*/# FBNeo 0.9, 1 drivers/' "$T/root/config/romcheck.txt"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 30)" "")
expect "grep -q 'romcheck.txt is from another FBNeo' $T/root/logs/boot.log && grep -q '(2 complete, 1 checked now)' $T/root/logs/boot.log" "a check made by another FBNeo is done again"
# clones hidden, but the parent is incomplete: the clone still shows
T=$(newroot t23b)
cp "$SETS/pacman/pacman.zip" "$T/root/roms/"
python3 - "$SETS/pacman/puckman.zip" "$T/root/roms/puckman.zip" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z, zipfile.ZipFile(sys.argv[2], "w") as out:
    for n in z.namelist():
        if n != "pm1_prg8.6p":
            out.writestr(n, z.read(n))
PY
echo "show_clones=0" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;30:$CROSS;32:0;$(QUITAT 100)" "")
expect "grep -q 'puckman: 1 ROM(s) missing' $T/root/logs/boot.log && grep -q 'loading .*/roms/pacman.zip' $T/root/logs/boot.log" "Puck Man incomplete: Pac-Man shows (and starts) with clones hidden"
# a ROM bigger than the set says (a bad dump or an overdump): read up to the size FBNeo wants
T=$(newroot t23c)
python3 - "$SETS/pacman/pacman.zip" "$T/root/roms/pacman.zip" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z, zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED) as out:
    for n in z.namelist():
        d = z.read(n)
        out.writestr(n, d + bytes(len(d)) if n == "pacman.6e" else d)
PY
cp "$SETS/pacman/puckman.zip" "$T/root/roms/"
rc=$(run "$T" "0:0;$(QUITAT 120)" "100" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && $CHECK $T/dump/flip00100.ppm 960 540 red >/dev/null" "a doubled pacman.6e: the first 4 KB used, the game runs"
nosan "$T"
# DIP switches: Acrobatic Dog-Fight has two groups called "Unused"; each keeps its own setting
mkset dogfgt
o=$(TMPDIR=$WORK "$HEADLESS" dips "$SETS/dogfgt" dogfgt 2>"$WORK/h23.err"); rc=$?
expect "[ $rc = 0 ] && echo '$o' | grep -q '1 repeated name(s), .* read back: same'" "repeated DIP names saved and read back apart ($(echo "$o" | tail -1))"
expect "grep -q '^Unused=' $WORK/fbneo-headless/dogfgt.dip" "the .dip file keeps the first group's plain name (older files still load)"
expect "! grep -q 'AddressSanitizer\|runtime error' $WORK/h23.err" "no sanitizer reports"
fi

if want 24; then
echo "== 24. Settings, BIOS sets: which BIOS sets your games need, and whether each is there and complete"
T=$(newroot t24)
addset pacman "$T/root/roms"
mkset mslug
cp "$SETS/mslug/mslug.zip" "$T/root/roms/" # Metal Slug without neogeo.zip
# Triangle -> Settings; Up x6 from Shader: Back, Updates, Debug logs, Language, Network shares (2.0), BIOS sets; Cross -> the
# BIOS screen; Circle x2; quit
PAD="0:0;30:$TRIANGLE;32:0;40:$UP;42:0;48:$UP;50:0;56:$UP;58:0;64:$UP;66:0;68:$UP;70:0;72:$UP;73:0;76:$CROSS;78:0;100:$CIRCLE;102:0;110:$CIRCLE;112:0;$(SHELFQUIT_AT 130)"
rc=$(run "$T" "$PAD" "90")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[bios\] neogeo.zip (Neo Geo): not found; needed by 1 of your games' $T/root/logs/boot.log" "neogeo.zip missing, needed by Metal Slug"
expect "grep -q '\[bios\] pgm.zip (.*): not found; needed by 0 of your games' $T/root/logs/boot.log" "the other BIOS sets are listed too (PGM: none of your games)"
expect "grep -q '\[bios\] screen: [0-9]* BIOS set(s)' $T/root/logs/boot.log" "Settings, BIOS sets opened the BIOS screen"
expect "[ -f $T/dump/flip00090.ppm ]" "the BIOS screen was drawn"
mkset neogeo
cp "$SETS/neogeo/neogeo.zip" "$T/root/roms/"
rc=$(run "$T" "$PAD" "")
expect "grep -q '\[bios\] neogeo.zip (Neo Geo): OK; needed by 1 of your games' $T/root/logs/boot.log" "neogeo.zip added: OK"
python3 - "$SETS/neogeo/neogeo.zip" "$T/root/roms/neogeo.zip" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as z, zipfile.ZipFile(sys.argv[2], "w") as out:
    for n in z.namelist():
        if n != "sfix.sfix":
            out.writestr(n, z.read(n))
PY
rc=$(run "$T" "$PAD" "")
expect "grep -q '\[bios\] neogeo.zip (Neo Geo): incomplete, 1 ROM(s) missing, first sfix.sfix' $T/root/logs/boot.log" "a neogeo.zip without sfix.sfix: incomplete, the ROM named"
nosan "$T"
fi

if want 25; then
echo "== 25. the helper's own HTTPS (Mbed TLS): certificate checked, kept connection, chunks, redirects, 404"
stop_helpers25() { pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; sleep 0.3; }
stop_helpers25
C=$WORK/t25-certs; rm -rf "$C"; mkdir -p "$C"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$C/ca.key" -out "$C/ca.pem" -days 30 -subj "/CN=FBNeo Test CA" 2>/dev/null
openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$C/srv.key" -out "$C/srv.csr" -subj "/CN=localhost" 2>/dev/null
printf 'subjectAltName=DNS:localhost\nbasicConstraints=CA:FALSE\n' >"$C/ext.cnf"
openssl x509 -req -in "$C/srv.csr" -CA "$C/ca.pem" -CAkey "$C/ca.key" -CAcreateserial -out "$C/srv.pem" -days 30 -extfile "$C/ext.cnf" 2>/dev/null
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$C/other.key" -out "$C/other.pem" -days 30 -subj "/CN=localhost" -addext "subjectAltName=DNS:localhost" 2>/dev/null
SRVROOT=$WORK/t25-srv; rm -rf "$SRVROOT"; mkdir -p "$SRVROOT/Repo/Named_Boxarts"
python3 -c "
from PIL import Image
for n,c in [('A b',(255,0,0)),('B',(0,255,0)),('C',(0,0,255))]: Image.new('RGB',(512,357),c).save('$SRVROOT/Repo/Named_Boxarts/'+n+'.png')"
PORT=18443
tls_case() { # name cert key mode host -> $T with the helper's run in it
	T=$(newroot "t25-$1")
	mkdir -p "$T/root/covers"
	python3 tests/https_server.py "$SRVROOT" $PORT "$2" "$3" "$4" 2>"$T/server.txt" &
	local sp=$!
	sleep 0.6
	local u="https://$5:$PORT"
	printf 'FBNeo/A.png\t%s/Repo/Named_Boxarts/A%%20b.png\nFBNeo/B.png\t%s/chunked/Repo/Named_Boxarts/B.png\nFBNeo/C.png\t%s/moved/Repo/Named_Boxarts/C.png\nFBNeo/D.png\t%s/Repo/Named_Boxarts/D.png\n' "$u" "$u" "$u" "$u" >"$T/root/covers/wanted.txt"
	FBNEO_EXTRA_CA=$C/ca.pem FBNEO_PS5_ROOT=$T/root ASAN_OPTIONS=detect_leaks=0 timeout ${6:-6} "$HELPER" >"$T/helper.txt" 2>&1
	kill $sp 2>/dev/null; wait $sp 2>/dev/null
	stop_helpers25
}
tls_case good "$C/srv.pem" "$C/srv.key" keep localhost
H="$T/root/logs/helper.log"; D="$T/root/covers/FBNeo"; S="$SRVROOT/Repo/Named_Boxarts"
expect "grep -q '\[https\] Mbed TLS 3\.6\.[0-9]*: [0-9]* CA certificate(s), + the extra CA' $H" "Mbed TLS set up with Mozilla's CA list (+ the test CA)"
expect "cmp -s '$D/A.png' '$S/A b.png'" "a cover over HTTPS (Content-Length)"
expect "cmp -s '$D/B.png' '$S/B.png'" "a chunked answer"
expect "cmp -s '$D/C.png' '$S/C.png' && grep -q 'GET /moved/' $T/server.txt" "a redirect followed"
expect "[ -f '$D/D.missing' ] && [ ! -f '$D/D.png' ]" "a 404: marked missing"
expect "[ \$(grep -c 'kept connection' $H) = 3 ]" "one connection for the four requests"
expect "! grep -q '\[http\] ' $H" "the helper doesn't use libSceHttp2"
expect "! grep -q 'runtime error\|AddressSanitizer' $T/helper.txt" "no sanitizer reports"
tls_case untrusted "$C/other.pem" "$C/other.key" keep localhost 4
H="$T/root/logs/helper.log"; D="$T/root/covers/FBNeo"
expect "grep -q 'Certificate verification failed' $H && [ -z \"\$(ls $D 2>/dev/null)\" ]" "a certificate from an unknown CA: refused, nothing saved, nothing marked missing"
tls_case wrongname "$C/srv.pem" "$C/srv.key" keep 127.0.0.1 4
H="$T/root/logs/helper.log"; D="$T/root/covers/FBNeo"
expect "grep -q 'Certificate verification failed' $H && [ -z \"\$(ls $D 2>/dev/null)\" ]" "a certificate for another name: refused"
tls_case closing "$C/srv.pem" "$C/srv.key" drop localhost
D="$T/root/covers/FBNeo"
expect "[ -f '$D/A.png' ] && [ -f '$D/B.png' ] && [ -f '$D/C.png' ]" "a server that closes kept connections: a new one each time"
fi

if want 26; then
echo "== 26. the new title ID (PPSA99924): nothing under the old one (PPSA99012) is touched; our old version is named"
NEWID=PPSA99924; OLDID=PPSA99012
OURS="UP9000-${OLDID}_00-FBNEOPS500000001"; OTHER="UP9000-${OLDID}_00-ANOTHERAPP000001"
stop26() { pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; sleep 0.3; }
waitfor26() { for i in $(seq 1 80); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
oldapp() { # dir content-id -> an app folder under the old ID: ours (as 1.8 left it) or another app's
	mkdir -p "$1/homebrew/$OLDID/sce_sys" "$1/homebrew/$OLDID/sce_module"
	sed "s/$NEWID/$OLDID/g; s/$OURS/$2/" app/sce_sys/param.json >"$1/homebrew/$OLDID/sce_sys/param.json"
	echo old-eboot >"$1/homebrew/$OLDID/eboot.bin"; echo old-icon >"$1/homebrew/$OLDID/sce_sys/icon0.png"
}
snap() { (cd "$1/homebrew/$OLDID" && find . -type f -exec md5sum {} + | sort); }
inst26() {
	FBNEO_PS5_ROOT=$1/root FBNEO_PS5_HOMEBREW=$1/homebrew FBNEO_PS5_APPMETA=$1/appmeta ASAN_OPTIONS=detect_leaks=0 timeout 60 "$INSTALLER" >>"$1/inst.txt" 2>&1
}
stop26
# a: our old version under the old ID: left exactly as it is, the new one installed beside it, the notification names it
T=$(newroot t26a); oldapp "$T" "$OURS"; mkdir -p "$T/appmeta/$OLDID"; echo old >"$T/appmeta/$OLDID/icon0.png"
snap "$T" >"$T/before.txt"
inst26 "$T" &
expect "waitfor26 $T/root/logs/installer.log 'listening on 127.0.0.1'" "installed, then stays as the helper"
expect "cmp -s $T/homebrew/$NEWID/eboot.bin tests/fake-eboot.bin && grep -q '\"titleId\": \"$NEWID\"' $T/homebrew/$NEWID/sce_sys/param.json" "the app installed as $NEWID"
expect "snap $T | cmp -s - $T/before.txt && grep -q old $T/appmeta/$OLDID/icon0.png" "the old folder $OLDID and its home-screen art: untouched"
expect "grep -q 'Its title ID is now $NEWID. The old version ($OLDID) is left alone: to remove it, delete its folder /data/homebrew/$OLDID' $T/inst.txt" "the notification names the old version and how to delete it"
stop26
# b: another app's folder under the old ID: untouched, and not named
T=$(newroot t26b); oldapp "$T" "$OTHER"; snap "$T" >"$T/before.txt"
inst26 "$T" &
expect "waitfor26 $T/root/logs/installer.log 'listening on 127.0.0.1'" "installed"
expect "snap $T | cmp -s - $T/before.txt && grep -q 'another app.s folder, left as it is' $T/root/logs/installer.log" "another app's $OLDID folder: untouched"
expect "! grep -q 'title ID is now' $T/inst.txt && cmp -s $T/homebrew/$NEWID/eboot.bin tests/fake-eboot.bin" "nothing said about it; ours installed as $NEWID"
stop26
# c: nothing under the old ID: a plain install
T=$(newroot t26c)
inst26 "$T" &
expect "waitfor26 $T/root/logs/installer.log 'listening on 127.0.0.1'" "installed"
expect "[ ! -e $T/homebrew/$OLDID ] && ! grep -q 'title ID is now' $T/inst.txt" "no old version: nothing made or said under $OLDID"
expect "! grep -q 'runtime error\|AddressSanitizer' $WORK/t26a/inst.txt $WORK/t26b/inst.txt $T/inst.txt" "no sanitizer reports"
stop26
fi

if want 27; then
echo "== 27. updates from GitHub's releases (Settings, SYSTEM, Updates): the helper checks, downloads, checks every file, installs"
T=$(newroot t27)
UPD="python3 tests/update_client.py $FBNEO_HELPER_PORT"
stop27() { pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; pkill -f 'http.server 1[89][0-9][0-9][0-9]' 2>/dev/null; sleep 0.3; }
waitfor27() { for i in $(seq 1 80); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
stop27
SRV=$T/srv; mkdir -p "$SRV" "$T/appmeta/PPSA99924"; echo old >"$T/appmeta/PPSA99924/icon0.png"
SPORT=$((18000 + RANDOM % 1900))
(cd "$SRV" && exec python3 -m http.server $SPORT --bind 127.0.0.1 >/dev/null 2>&1) &
# the release: the installed app with a new eboot, a newer param.json, a new file; the old manifest lists a file that goes
release() { # tag contentVersion [bad]
	rm -rf "$T/rel" && mkdir -p "$T/rel" && cp -r "$T/homebrew/PPSA99924" "$T/rel/PPSA99924" && rm -f "$T/rel/PPSA99924/manifest.sha256" "$T/rel/PPSA99924/sce_sys/old.bin"
	echo "eboot $1" >"$T/rel/PPSA99924/eboot.bin"; echo "new art" >"$T/rel/PPSA99924/sce_sys/icon0.png"; echo extra >"$T/rel/PPSA99924/sce_sys/extra.bin"
	sed -i "s/\"contentVersion\": \"[0-9.]*\"/\"contentVersion\": \"$2\"/" "$T/rel/PPSA99924/sce_sys/param.json"
	python3 tools/make_release_zip.py "$T/rel/PPSA99924" PPSA99924 "$SRV/FBNeoPS5-$1-PPSA99924.zip" >/dev/null
	local sha size
	sha=$(sha256sum "$SRV/FBNeoPS5-$1-PPSA99924.zip" | cut -c1-64); size=$(stat -c %s "$SRV/FBNeoPS5-$1-PPSA99924.zip")
	[ -n "${3:-}" ] && sha=0000${sha:4}
	printf '{"tag_name":"%s","name":"Genesis Plus GX PS5 %s","assets":[{"name":"FBNeoPS5-%s.elf","size":1,"browser_download_url":"http://127.0.0.1:%s/x.elf"},{"name":"FBNeoPS5-%s-PPSA99924.zip","size":%s,"digest":"sha256:%s","browser_download_url":"http://127.0.0.1:%s/FBNeoPS5-%s-PPSA99924.zip"}]}' \
		"$1" "$1" "$1" $SPORT "$1" $size $sha $SPORT "$1" >"$SRV/latest.json"
}
# the app installed by the payload (1.9), which then stays as the helper; the updater asks the test server
FBNEO_UPDATE_API=http://127.0.0.1:$SPORT/latest.json FBNEO_PS5_ROOT=$T/root FBNEO_PS5_HOMEBREW=$T/homebrew FBNEO_PS5_APPMETA=$T/appmeta \
	ASAN_OPTIONS=detect_leaks=0 timeout 120 "$INSTALLER" >"$T/inst.txt" 2>&1 &
expect "waitfor27 $T/root/logs/installer.log 'listening on 127.0.0.1'" "the payload installed 1.9 and serves as the helper"
expect "[ \"\$($UPD status 1.9 | cut -d'|' -f1)\" = idle ]" "the updater answers: idle"
release v1.9 01.090.000
expect "$UPD check 1.9 --until uptodate,failed | grep -q '^uptodate|1.9|'" "the newest release is this version: up to date"
echo gone >"$T/homebrew/PPSA99924/sce_sys/old.bin"
printf '%s *sce_sys/old.bin\n' "$(sha256sum <"$T/homebrew/PPSA99924/sce_sys/old.bin" | cut -c1-64)" >"$T/homebrew/PPSA99924/manifest.sha256"
release v9.9 99.000.000 bad
expect "$UPD check 1.9 --until available,failed | grep -q '^available|9.9|'" "a newer release (9.9): available, with its size"
cp "$T/homebrew/PPSA99924/eboot.bin" "$T/eboot.before"
expect "$UPD install 1.9 --until done,failed | grep -q \"^failed|.*SHA-256 doesn't match\"" "a download whose SHA-256 isn't GitHub's: refused"
expect "cmp -s $T/homebrew/PPSA99924/eboot.bin $T/eboot.before && [ -z \"\$(find $T/homebrew -name '*.new')\" ]" "and nothing was changed"
release v9.9 99.000.000
expect "$UPD check 1.9 --until available,failed | grep -q '^available|9.9|'" "checked again"
expect "$UPD install 1.9 --until done,failed | grep -q '^done|9.9|'" "downloaded, every file checked, installed"
expect "grep -q 'eboot v9.9' $T/homebrew/PPSA99924/eboot.bin && grep -q '\"contentVersion\": \"99.000.000\"' $T/homebrew/PPSA99924/sce_sys/param.json" "the new eboot.bin and param.json in place"
expect "[ -f $T/homebrew/PPSA99924/sce_sys/extra.bin ] && [ ! -e $T/homebrew/PPSA99924/sce_sys/old.bin ] && grep -q 'sce_sys/extra.bin' $T/homebrew/PPSA99924/manifest.sha256" "a new file added, one the old manifest had removed, the manifest kept"
expect "grep -q 'new art' $T/appmeta/PPSA99924/icon0.png && [ -z \"\$(find $T/homebrew -name '*.new')\" ]" "the home screen's copy of the art refreshed; no .new files left"
expect "$UPD status 9.9 | grep -q '^done|'" "the result stays until the app is opened again"
stop27
(cd "$SRV" && exec python3 -m http.server $SPORT --bind 127.0.0.1 >/dev/null 2>&1) &
# the old payload sent again (an autoload): the newer version is left alone
FBNEO_UPDATE_API=http://127.0.0.1:$SPORT/latest.json FBNEO_PS5_ROOT=$T/root FBNEO_PS5_HOMEBREW=$T/homebrew FBNEO_PS5_APPMETA=$T/appmeta \
	ASAN_OPTIONS=detect_leaks=0 timeout 120 "$INSTALLER" >"$T/inst2.txt" 2>&1 &
expect "waitfor27 $T/inst2.txt 'a newer version is installed'" "an older payload sent again: says a newer version is installed"
expect "grep -q 'eboot v9.9' $T/homebrew/PPSA99924/eboot.bin && grep -q 'new art' $T/appmeta/PPSA99924/icon0.png" "and leaves the update (and its art) as they are"
expect "$UPD check 9.9 --until uptodate,available,failed | grep -q '^uptodate|9.9|'" "the app says which version it is: an older helper finds it up to date"
stop27
# the app: at start the daily check (the helper finds 9.9); Settings (Triangle), Up twice to "Updates" (it shows
# "Install 9.9"), Cross: the helper installs it
T2=$(newroot t27b)
(cd "$SRV" && exec python3 -m http.server $SPORT --bind 127.0.0.1 >/dev/null 2>&1) &
FBNEO_UPDATE_API=http://127.0.0.1:$SPORT/latest.json FBNEO_PS5_ROOT=$T2/root FBNEO_PS5_HOMEBREW=$T2/homebrew FBNEO_PS5_APPMETA=$T2/appmeta \
	ASAN_OPTIONS=detect_leaks=0 timeout 120 "$INSTALLER" >"$T2/inst.txt" 2>&1 &
waitfor27 $T2/root/logs/installer.log 'listening on 127.0.0.1'
addset ponpoko "$T2/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_PS5_APPMETA=$T2/appmeta run "$T2" "0:0;30:$TRIANGLE;32:0;40:$UP;42:0;46:$UP;48:0;56:$CROSS;58:0;150:$CIRCLE;152:0;$(SHELFQUIT_AT 170)" "54,140")
expect "grep -q 'daily check asked of the helper' $T2/root/logs/boot.log && [ -f $T2/root/update-check.txt ]" "at start: the daily check asked of the helper"
expect "grep -q 'update install' $T2/root/logs/installer.log && grep -q 'eboot v9.9' $T2/homebrew/PPSA99924/eboot.bin" "Cross on \"Install 9.9\": the helper installs it"
expect "grep -q 'is available: Settings, SYSTEM, Updates' $T2/inst.txt $T2/root/logs/installer.log" "the daily check found 9.9: a notification says so"
nosan "$T2"
stop27
fi

if want 28; then
echo "== 28. a big library: the scan stays quick (each zip stat'ed once; the ROM check remembered); the screen says how far it is"
T=$(newroot t28)
python3 - ../src/burn/drv "$T/root/roms" <<'PY'
import glob, os, random, re, sys, zipfile
names = set()
for d in ("pre90s", "pst90s", "neogeo", "capcom", "konami", "cave", "taito", "sega", "toaplan", "irem", "dataeast"):
    for f in glob.glob(os.path.join(sys.argv[1], d, "*.cpp")):
        names.update(re.findall(r'struct BurnDriver BurnDrv\w+ = \{\s*"([a-z0-9_]+)"', open(f, errors="replace").read()))
random.seed(5)
for n in random.sample(sorted(names), 1500):
    with zipfile.ZipFile(os.path.join(sys.argv[2], n + ".zip"), "w") as z:
        z.writestr("dummy.bin", b"\0" * 1024)
PY
scan_time() { python3 - "$1" <<'PY'
import re, sys
t = {}
for line in open(sys.argv[1], errors='replace'):
    m = re.match(r'\[\s*([0-9.]+)\] \[(boot|games)\] (FBNeo PS5 |1500 archive)', line)
    if m: t.setdefault(m.group(2), float(m.group(1)))
print('%.2f' % (t['games'] - t['boot']) if 'boot' in t and 'games' in t else '99')
PY
}
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 100)" "")
first=$(scan_time $T/root/logs/boot.log)
expect "[ $rc = 0 ] && grep -q '\[games\] 1500 archive(s): [0-9]* arcade set(s) (0 complete, [0-9]* checked now)' $T/root/logs/boot.log" "1500 zips found, their sets checked"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 100)" "")
second=$(scan_time $T/root/logs/boot.log)
expect "grep -q '\[games\] 1500 archive(s): [0-9]* arcade set(s) (0 complete, 0 checked now)' $T/root/logs/boot.log" "the next start: nothing checked again (the cache)"
expect "python3 -c 'import sys; sys.exit(0 if float(\"$first\") < 8 and float(\"$second\") < 3 else 1)'" "first scan ${first} s (under 8), the next ${second} s (under 3)"
nosan "$T"
fi

if want 29; then
echo "== 29. languages: English by default; Spanish, Portuguese (Brazil), French and German translated"
expect "python3 $PWD/tests/check_i18n.py $PWD/frontend/fe_i18n.cpp >/dev/null" "every translation has its five languages and the English format specifiers"
if [ ! -d "$SETS/v-ponpoko-drop" ]; then
	mkdir -p "$SETS/v-ponpoko-drop"
	ASAN_OPTIONS=detect_leaks=0 $FAKE ponpoko "$SETS/v-ponpoko-drop" --drop 2 >/dev/null 2>&1
fi
mkset mslug
for L in 1 2 3 4; do
	T=$(newroot t29_$L)
	echo "language=$L" >>"$T/root/fbneo-ps5.ini"
	echo "controller_1=2" >>"$T/root/fbneo-ps5.ini" # (2.1) the game starts with the message "Controller 1: Player 2"
	addset ponpoko "$T/root/roms"
	cp "$SETS/mslug/mslug.zip" "$T/root/roms/" # Metal Slug without neogeo.zip: a BIOS set needed and missing
	# the settings screen: every row (Down x39 back to Shader; 2.5: TATE mode; 2.6: Border, Library view, Download all borders), then Up x6 to BIOS sets, its screen, back out
	pad="0:0;20:$TRIANGLE;22:0"; f=30
	for i in $(seq 1 39); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	for i in $(seq 1 6); do pad="$pad;$f:$UP;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 10))
	for i in $(seq 1 6); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CIRCLE;$((f + 2)):0;$((f + 10)):$CIRCLE;$((f + 12)):0"; f=$((f + 30))
	# the game (Cross on the shelf), its pause menu: DIP switches, save a state, every row, load it, settings over it
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 100))
	pad="$pad;$f:$L3R3;$((f + 2)):0"; f=$((f + 10))
	for i in $(seq 1 4); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 10))
	for i in $(seq 1 3); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CIRCLE;$((f + 2)):0"; f=$((f + 10))
	for i in $(seq 1 3); do pad="$pad;$f:$UP;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 20))
	# every row back to Load state (2.7: 15 rows, Cheats added)
	for i in $(seq 1 16); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 60))
	pad="$pad;$f:$L3R3;$((f + 2)):0"; f=$((f + 10)) # (2.1) Choose players: shown, cancelled (Circle), resume (Circle)
	for i in $(seq 1 5); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 20))
	pad="$pad;$f:$CIRCLE;$((f + 2)):0"; f=$((f + 10))
	pad="$pad;$f:$CIRCLE;$((f + 2)):0"; f=$((f + 30))
	pad="$pad;$f:$L3R3;$((f + 2)):0"; f=$((f + 10))
	for i in $(seq 1 9); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CROSS;$((f + 2)):0"; f=$((f + 10))
	for i in $(seq 1 4); do pad="$pad;$f:$DOWN;$((f + 2)):0"; f=$((f + 6)); done
	pad="$pad;$f:$CIRCLE;$((f + 2)):0;$((f + 10)):$CIRCLE;$((f + 12)):0;$(QUITAT $((f + 30)))"
	rm -f $T/missing.txt
	rc=$(FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T" "$pad" "")
	ok1=$([ $rc = 0 ] && grep -q '\[players\] cancelled' $T/root/logs/boot.log && grep -q 'load state 1: ok' $T/root/logs/boot.log && grep -q 'save state 1: ok' $T/root/logs/boot.log && grep -q '\[bios\] screen' $T/root/logs/boot.log && grep -q '\[emu\] message: ' $T/root/logs/boot.log && echo y)
	# a game that won't start (a ROM missing): its message box; then no games on the shelf, and its quit question
	T2=$(newroot t29b_$L)
	echo "language=$L" >>"$T2/root/fbneo-ps5.ini"
	mkdir -p "$T2/root/roms/bad"
	cp "$SETS/v-ponpoko-drop/ponpoko.zip" "$T2/root/roms/bad/"
	rc2=$(FBNEO_HOST_I18N_MISSING=$T/missing.txt MAXFLIPS=300 run "$T2" "0:0;60:$CROSS;62:0" "" "$T2/root/roms/bad/ponpoko.zip")
	rm -rf "$T2/root/roms/bad"
	cp "$SETS/mslug/mslug.zip" "$T2/root/roms/"
	rc3=$(FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T2" "0:0;$(SHELFQUIT_AT 60)" "")
	# what was shown untranslated: only names (the games', the boards', the DIP switches', the buttons', the shaders')
	python3 - $T/missing.txt $PWD/frontend/fe_i18n.cpp ../src/burn/drv/pre90s/d_pacman.cpp > $T/untranslated.txt <<'PY'
import re, sys
src = open(sys.argv[2], encoding='utf-8').read()
translated = set(re.findall(r'"((?:[^"\\]|\\.)*)"', src))
spec = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z)?[diouxXeEfgGcsp])')
# a text printed from a translated format: the format as a pattern
formats = [re.compile('^' + ''.join('.*' if spec.fullmatch(part) else re.escape(part)
                                    for part in re.split('(' + spec.pattern + ')', f)) + '$', re.S)
           for f in translated if '%' in f]
driver = set(re.findall(r'"([^"]*)"', open(sys.argv[3], errors='replace').read()))
names = {'L1', 'R1', 'L2', 'R2', 'OPTIONS', 'English', 'Español', 'Português (Brasil)', 'Français', 'Deutsch',
         'CRT Easymode style', 'Capcom', 'Neo Geo', 'Sega', 'Konami', 'Taito', 'Toaplan, Cave, Psikyo', 'Data East',
         'Irem', 'Midway', 'IGS'}
for line in open(sys.argv[1], encoding='utf-8'):
    t = line.rstrip('\n')
    if t in translated or t in names or not re.search('[A-Za-z]{2}', t):
        continue
    if any(f.match(t) for f in formats):
        continue
    d = t[:-2] if t.endswith(' *') else t
    if d in driver or re.search(r'ponpoko|Ponpoko|\.zip  -  ', t) or re.match(r'^\S+ \d  \(', t):
        continue
    print(t)
PY
	expect "[ \"$ok1\" = y ] && [ $rc2 = 0 ] && [ $rc3 = 0 ] && [ ! -s $T/untranslated.txt ]" "language $L: every menu text shown is translated ($(head -c 300 $T/untranslated.txt | tr '\n' '|'))"
	nosan "$T"
	nosan "$T2"
done
# the network screens (2.0): Settings, Network shares with a share that does not connect, Add a share, the keyboard on
# Server (Circle closes it), the share type switched to NFS, Circle asks to discard (Up, Cross: discard), Connect again;
# back to the shelf: R1 to its Network tab (the share's state), Square scans again, L1 back; a set on a share that is
# not checked yet, its card's line; quit. Network shares is Up five times from Shader (Back, Updates, Debug logs,
# Language, Network shares).
for L in 1 2 3 4; do
	T=$(newroot t29net_$L)
	echo "language=$L" >>"$T/root/fbneo-ps5.ini"
	echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
	addset ponpoko "$T/root/roms"
	key() { pad="$pad;$f:$1;$((f + 2)):0"; f=$((f + ${2:-6})); } # one press, then the next one $2 flips later
	pad="0:0;20:$TRIANGLE;22:0"; f=30
	for i in $(seq 1 5); do key $UP; done
	key $CROSS 20; key $DOWN; key $CROSS 20; key $CROSS 20; key $CIRCLE 20
	key $UP; key $RIGHT 20; key $CIRCLE 20; key $UP; key $CROSS 20
	key $DOWN; key $CROSS 20; key $CIRCLE 20; key $CIRCLE 30
	key $R1 30; key $SQUARE 60; key $L1 30
	key $OPTIONS 10; key $CROSS 10
	rm -f $T/missing.txt
	rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DIR=$T/nothing FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T" "$pad" "")
	# a set on a share, its check slow (2 s a read): its card says it is not checked yet; its BIOS sets screen row too
	mkset bstarsh
	T2=$(newroot t29netb_$L)
	echo "language=$L" >>"$T2/root/fbneo-ps5.ini"
	mkdir -p "$T2/share"
	addset bstarsh "$T2/share"
	echo "smb://10.0.0.5/games" >"$T2/root/shares.txt"
	pad="0:0"; f=200 # (the share connected and its sets listed by then; their check, 2 s a read, still running)
	key $TRIANGLE 20; for i in $(seq 1 6); do key $UP; done; key $CROSS 20; key $CIRCLE 10; key $CIRCLE 20
	key $OPTIONS 10; key $CROSS 10
	rc2=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DELAY_MS=2000 FBNEO_HOST_NETFS_DIR=$T2/share FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T2" "$pad" "")
	python3 - $T/missing.txt $PWD/frontend/fe_i18n.cpp > $T/untranslated.txt <<'PY'
import os, re, sys
src = open(sys.argv[2], encoding='utf-8').read()
translated = set(re.findall(r'"((?:[^"\\]|\\.)*)"', src))
spec = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z)?[diouxXeEfgGcsp])')
formats = [re.compile('^' + ''.join('.*' if spec.fullmatch(part) else re.escape(part)
                                    for part in re.split('(' + spec.pattern + ')', f)) + '$', re.S)
           for f in translated if '%' in f]
names = {'L1', 'R1', 'L2', 'R2', 'L3', 'R3', 'OPTIONS', 'English', 'Español', 'Português (Brasil)', 'Français', 'Deutsch',
         'SMB (Windows, Samba, NAS)', 'NFS', 'USB', 'Capcom', 'Neo Geo', 'Classics', 'Other'}
for line in (open(sys.argv[1], encoding='utf-8') if os.path.exists(sys.argv[1]) else []):
    t = line.rstrip('\n')
    if t in translated or t in names or not re.search('[A-Za-z]{2}', t) or re.fullmatch(r'[\d%. ]+', t):
        continue
    if any(f.match(t) for f in formats):
        continue
    if re.search(r'ponpoko|Ponpoko|bstars|Baseball|\.zip  -  ', t):
        continue
    print(t)
PY
	expect "[ $rc = 0 ] && [ $rc2 = 0 ] && grep -q 'network tab: scan again' $T/root/logs/boot.log && grep -q '(not checked yet)' $T2/root/logs/boot.log && grep -q '\[bios\] screen' $T2/root/logs/boot.log && [ -s $T/missing.txt ] && [ ! -s $T/untranslated.txt ]" "language $L: the network screens, the Network tab and a set not checked yet are translated ($(head -c 200 $T/untranslated.txt | tr '\n' '|'))"
	nosan "$T"
	nosan "$T2"
done
# English stays the default: no setting, English on the screen (the texts pass through as they are)
T=$(newroot t29en)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T" "0:0;20:$TRIANGLE;22:0;40:$CIRCLE;42:0;$(SHELFQUIT_AT 60)" "")
expect "[ $rc = 0 ] && [ ! -s $T/missing.txt ] && grep -q '^language=0$' $T/root/fbneo-ps5.ini" "English by default (language=0): nothing is looked up"
fi

# ---- network shares (2.0): netfs, sets on a share, the Network shares screen, the shelf's storage tabs -------------------
# From NES FCEUmm PS5 1.1's groups 29-33 (Beetle PCE PS5 1.1.1's, thatboialex's design in Snes9x PS5). The host build's
# share backend (host/netfs_dirbackend.cpp) answers every smb:// and nfs:// address with the folder FBNEO_HOST_NETFS_DIR
# names.
# the active storage tab in a dump: Internal or Network (the pill in the accent colour, left or right of the middle)
tab_on() { python3 - "$1" "$2" <<'PY'
import sys
from PIL import Image
a = Image.open(sys.argv[1]).convert('RGB')
xs = [x for x in range(0, 1920) if a.getpixel((x, 20)) == (78, 62, 170)]
dark = [x for x in range(0, 1920) if a.getpixel((x, 20)) == (32, 30, 58)]
if not xs:
    sys.exit(1)
mid = (min(xs) + max(xs)) / 2
other = (min(dark) + max(dark)) / 2 if dark else None
on = 'Internal' if other is None or mid < other else 'Network'
sys.exit(0 if on == sys.argv[2] else 1)
PY
}
mkset bstarsh
mkset mslug

if want 30; then
echo "== 30. netfs: share addresses and redaction, routing, the libc --wrap layer, minizip and zlib on a share, the watchdog (in-memory share)"
NETFS_OUT=$(ASAN_OPTIONS=detect_leaks=1 timeout 120 "$PWD/build/host/test-netfs" 2>&1)
NETFS_RC=$?
echo "$NETFS_OUT" | tail -3 | sed 's/^/  /'
expect "[ $NETFS_RC = 0 ]" "netfs: every check passes"
expect "! echo \"\$NETFS_OUT\" | grep -q 'runtime error\|Sanitizer'" "no sanitizer reports"
fi

if want 31; then
echo "== 31. sets on a share: listed at once, checked in the background, started from the shelf with their parent and BIOS"
# a. Pac-Man and its parent at the share's root; a Neo Geo clone, its parent and the BIOS in a folder of it
T=$(newroot t31)
mkdir -p "$T/share/neogeo"
addset pacman "$T/share"
addset bstarsh "$T/share/neogeo"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
before=$(find "$T/share" -type f | wc -l)
# the shelf opens on the Network tab (no game on the console): B (Baseball Stars Professional, the parent then its
# clone), Right, Cross; back to the list, Down to P (Pac-Man), Cross; Up held: green
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=900 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;196:$RIGHT;198:0;200:$CROSS;202:0;330:$L3R3;332:0;340:$UP;342:0;344:$UP;346:0;350:$CROSS;352:0;450:$DOWN;452:0;480:$CROSS;482:0;600:$UP;640:0;$(QUITAT 700)" "190,580,620")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[net\] 1 share(s) in shares.txt' $T/root/logs/boot.log && grep -q '\[net\] Connected to smb://10.0.0.5/games' $T/root/logs/boot.log" "shares.txt read, the share connected"
expect "grep -q '\[games\] 5 archive(s): 4 arcade set(s) (0 complete, 0 checked now), .* 0 .7z, 5 on network shares ([0-9]* set(s) left to the background check)' $T/root/logs/boot.log" "the scan lists the 4 sets on the share without opening an archive (their checks, the BIOS's and the merged clones': left to the background)"
expect "grep -q '\[bios\] neogeo.zip (Neo Geo): on a share, checked in the background' $T/root/logs/boot.log" "the BIOS on the share: not checked by the scan"
expect "grep -q '\[games\] checking [0-9]* set(s) on network shares in the background' $T/root/logs/boot.log && grep -q '\[games\] network check pass: [0-9]* set(s) checked\$' $T/root/logs/boot.log" "the background pass checks them"
expect "grep -q '\[games\] 5 archive(s): 4 arcade set(s) (4 complete, 0 checked now), .* 5 on network shares (0 set(s) left' $T/root/logs/boot.log" "the next scan: all 4 complete, from the cache"
expect "grep -q '\[bios\] neogeo.zip (Neo Geo): OK; needed by 2 of your games' $T/root/logs/boot.log" "then the BIOS on the share: checked, OK"
expect "grep -q 'loading /smb/10.0.0.5/games/neogeo/bstarsh.zip' $T/root/logs/boot.log && grep -q 'running bstarsh \"Baseball Stars Professional (NGH-002)\"' $T/root/logs/boot.log" "a Neo Geo clone on the share starts, its parent and the BIOS from the same share"
expect "grep -q 'loading /smb/10.0.0.5/games/pacman.zip' $T/root/logs/boot.log && $CHECK $T/dump/flip00580.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00620.ppm 960 540 green >/dev/null" "Pac-Man from the share runs (red; Up: green)"
expect "[ \$(find $T/share -type f | wc -l) = $before ] && [ -f $T/root/saves/bstarsh.nvram -o -d $T/root/saves ]" "nothing is written to the share (saves stay on the console)"
expect "grep -q 'last_rom=/smb/10.0.0.5/games/pacman.zip' $T/root/fbneo-ps5.ini && grep -q 'last_tab=2' $T/root/fbneo-ps5.ini" "the shelf remembers the game and its tab"
expect "grep -q '\[shelf\] tab Network: 4 game(s)' $T/root/logs/boot.log && tab_on $T/dump/flip00190.ppm Network" "the shelf shows the Network tab"
nosan "$T"
# the next start reads no archive of the share before the shelf: everything is in romcheck.txt
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=300 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;$(SHELFQUIT_AT 200)" "")
expect "[ $rc = 0 ] && ! grep -q 'checking .* set(s) on network shares' $T/root/logs/boot.log && grep -q '(4 complete, 0 checked now)' $T/root/logs/boot.log" "the next start: no background check needed"
nosan "$T"
# b. a set whose BIOS is on no drive and no share: hidden once checked; with Show incomplete sets, starting it gives the
# usual message (the ROMs missing, the archives looked in)
T=$(newroot t31b)
mkdir -p "$T/share"
cp "$SETS/mslug/mslug.zip" "$T/share/"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
echo "show_incomplete=1" >>"$T/root/fbneo-ps5.ini"
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=600 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;200:$CROSS;202:0;260:$CROSS;262:0;$(SHELFQUIT_AT 300)" "240")
expect "[ $rc = 0 ] && grep -q '\[games\] mslug: [0-9]* ROM(s) missing, first' $T/root/logs/boot.log" "the background check finds Metal Slug incomplete (no neogeo.zip)"
expect "grep -q '\[burn\] mslug: [0-9]* ROM(s) missing (.*), looked in mslug.zip, neogeo.zip' $T/root/logs/boot.log && grep -q 'could not start mslug.zip' $T/out.txt" "starting it: the usual message, the missing ROMs and the archives looked in"
nosan "$T"
# c. a big set (Metal Slug and its BIOS stored, 32 MiB) on a share with 20 ms on every read: read as the driver starts
T=$(newroot t31c)
mkdir -p "$T/share"
for z in mslug neogeo; do (cd "$SETS/mslug" && python3 -c "import zipfile,sys; s=zipfile.ZipFile(sys.argv[1]); d=zipfile.ZipFile(sys.argv[2],'w',zipfile.ZIP_STORED); [d.writestr(i.filename, s.read(i.filename)) for i in s.infolist()]; d.close()" $z.zip "$T/share/$z.zip"); done
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DELAY_MS=20 MAXFLIPS=1500 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;400:$CROSS;402:0;$(QUITAT 900)" "")
expect "[ $rc = 0 ] && [ \$(stat -c %s $T/share/mslug.zip) -gt 25000000 ] && grep -q 'running mslug \"Metal Slug - Super Vehicle-001\"' $T/root/logs/boot.log" "a 27 MB stored set on a slow share starts"
expect "! grep -q 'in realtime' $T/root/logs/boot.log" "and the running game never waits for the share"
nosan "$T"
# d. a read error while the share stays connected (a link that drops, the watchdog) is not the archive's fault: nothing is
# kept, the set stays listed, the next start checks it again
T=$(newroot t31d)
mkdir -p "$T/share"
addset pacman "$T/share"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_EIO=pacman.zip MAXFLIPS=300 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;$(SHELFQUIT_AT 250)" "")
expect "[ $rc = 0 ] && grep -q '\[games\] pacman: an archive could not be read (pacman.zip): checked again next time' $T/root/logs/boot.log" "a read error: the pass says so"
expect "! grep -q '^pacman	' $T/root/config/romcheck.txt && grep -q '^puckman	' $T/root/config/romcheck.txt" "and keeps nothing for that set (the parent's own check is kept)"
expect "[ \$(grep -c 'pacman.zip -> \"Pac-Man (Midway)\"' $T/root/logs/boot.log) -ge 2 ]" "the set is still listed after the pass"
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=300 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;$(SHELFQUIT_AT 250)" "")
expect "[ $rc = 0 ] && grep -q '^pacman	' $T/root/config/romcheck.txt && grep -q '(2 complete, 0 checked now)' $T/root/logs/boot.log" "the next start checks it again"
nosan "$T"
# e. Settings (Triangle) while the pass reads (3 s a read): the pass stops first (Settings > Network shares may connect
# the shares again, which needs no other netfs call running); the set it was on is checked once Settings is left
T=$(newroot t31e)
mkdir -p "$T/share"
addset pacman "$T/share"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DELAY_MS=3000 MAXFLIPS=1200 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;60:$TRIANGLE;62:0;90:$CIRCLE;92:0;$(SHELFQUIT_AT 1100)" "")
expect "grep -q 'network check pass: [01] set(s) checked (stopped)' $T/root/logs/boot.log" "Settings stops the pass"
expect "grep -q '^pacman	' $T/root/config/romcheck.txt && grep -q '^puckman	' $T/root/config/romcheck.txt" "and both sets are checked once Settings is left"
nosan "$T"
# f. a share that does not connect: the shelf still works and says why; shares.txt is written with its comments when
# missing, a bad line is named by its number, never its text, and no password reaches a log
T=$(newroot t31f)
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DIR="$T/nothing" run "$T" "0:0;100:$OPTIONS;102:0;110:$CROSS;112:0" "")
expect "[ $rc = 0 ] && grep -q '\[games\] 0 archive(s)' $T/root/logs/boot.log && grep -q '\[net\] The folder games is not on 10.0.0.5' $T/root/logs/boot.log" "a share that does not connect leaves the shelf working, and says why"
nosan "$T"
T=$(newroot t31g)
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 40)" "")
expect "[ $rc = 0 ] && grep -q '^# FBNeo PS5 network shares' $T/root/shares.txt && ! grep -q '^smb://\|^nfs://' $T/root/shares.txt" "a commented shares.txt is written when there is none"
printf 'smb://bob@10.0.0.5/games?password=Hunter2x\nftp://10.0.0.5/x?password=Hunter2y\n' >"$T/root/shares.txt"
rc=$(FBNEO_HOST_NETFS_DIR="$T/nothing" run "$T" "0:0;$(SHELFQUIT_AT 40)" "")
expect "[ $rc = 0 ] && grep -q 'shares.txt line 2: ' $T/root/logs/boot.log && ! grep -rq 'Hunter2' $T/root/logs $T/out.txt" "a bad line is named by its number; no password in a log or on stdout"
nosan "$T"
fi

if want 32; then
echo "== 32. the Network shares screen: add, change, test and remove a share with the on-screen keyboard (Settings, Network shares)"
# tests/osk_pad.py turns the steps into a pad script (the keyboard's layout is its model). Settings is Triangle on the
# shelf; Up five times from Shader reaches Network shares (Back, Updates, Debug logs, Language, Network shares). Every run
# ends: Circle twice, OPTIONS, Cross.
net_pad() { python3 tests/osk_pad.py 2>/dev/null; }
net_quit='press CIRCLE 2
press OPTIONS
wait 8
press CROSS'
# a. a new share: server, share, folder with a space, user, a password that needs Shift and both kinds of symbols
T=$(newroot t32)
mkdir -p "$T/share"
PAD=$(net_pad <<STEPS
frame 40
press TRIANGLE
press UP 5
press CROSS
press CROSS
field 10.0.0.5
press DOWN
field games
press DOWN
field Arcade Sets
press DOWN
field jason
press DOWN
field Zq9@pw&1
press DOWN 6
press CROSS
wait 20
$net_quit
STEPS
)
rc=$(FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "$PAD" "")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "[ \"\$(tail -n 1 $T/root/shares.txt)\" = 'smb://jason@10.0.0.5/games/Arcade%20Sets?password=Zq9%40pw%261' ]" "the share is written as one escaped line"
expect "grep -q '^# FBNeo PS5 network shares' $T/root/shares.txt" "after the comments the app wrote"
expect "grep -q '\[net\] shares.txt: saved smb://jason@10.0.0.5/games/Arcade%20Sets' $T/root/logs/boot.log" "the log says what was saved"
expect "grep -q '\[net\] Connected to smb://jason@10.0.0.5/games/Arcade%20Sets' $T/root/logs/boot.log" "and the share connects at once, without a restart"
expect "! grep -rqE 'Zq9|pw%26' $T/root/logs $T/out.txt" "the password is in no log and not on stdout"
nosan "$T"
# b. change one share (its note stays), test the connection, remove the other
T=$(newroot t32b)
mkdir -p "$T/share/Sub" && echo x >"$T/share/a.zip"
printf '# my shares\nsmb://old/x   # my note\nnfs://nas/export/arcade\n' >"$T/root/shares.txt"
PAD=$(net_pad <<STEPS
frame 40
press TRIANGLE
press UP 5
press CROSS
press CROSS
press DOWN 3
field bob
press DOWN 6
press CROSS
wait 120
press DOWN
press CROSS
wait 20
press DOWN
press CROSS
press DOWN 7
press CROSS
wait 8
press UP
press CROSS
wait 20
$net_quit
STEPS
)
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "$PAD" "")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "[ \"\$(cat $T/root/shares.txt)\" = \"\$(printf '# my shares\nsmb://bob@old/x   # my note')\" ]" "one line changed (note kept), the other was removed, the comment stays"
expect "grep -q '\[net\] test of smb://bob@old/x: Connected. The folder has 1 file and 1 folder.' $T/root/logs/boot.log" "Test connection reports what is in the folder"
expect "grep -q '\[net\] shares.txt: removed nfs://nas/export/arcade' $T/root/logs/boot.log" "the removal is logged"
nosan "$T"
# c. Save with nothing filled in changes nothing
T=$(newroot t32c)
PAD=$(net_pad <<STEPS
frame 40
press TRIANGLE
press UP 5
press CROSS
press CROSS
press DOWN 10
press CROSS
wait 8
press CIRCLE
$net_quit
STEPS
)
rc=$(run "$T" "$PAD" "")
expect "[ $rc = 0 ] && ! grep -q '^smb://\|^nfs://' $T/root/shares.txt" "an empty form is not saved (and Circle on a form with no changes leaves it at once)"
nosan "$T"
# d. over a game (Settings from the pause menu) the row is there but can't be chosen (the game may be reading from a
# share): the pause menu, Down nine times to Settings; there Up six times from Shader passes Network shares and lands on
# Show incomplete sets (Back, Updates, Debug logs, Language, BIOS sets, Show incomplete sets), which Cross switches on
T=$(newroot t32d)
addset ponpoko "$T/root/roms"
pad="0:0"; f=100
key() { pad="$pad;$f:$1;$((f + 2)):0"; f=$((f + ${2:-8})); }
key $L3R3 12; for i in $(seq 1 9); do key $DOWN; done; key $CROSS 12
for i in $(seq 1 6); do key $UP; done; key $CROSS; key $CIRCLE 12; key $CIRCLE 20
pad="$pad;$(QUITAT $f)"
rc=$(MAXFLIPS=900 run "$T" "$pad" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q '^show_incomplete=1' $T/root/fbneo-ps5.ini" "over a game: Network shares is skipped (Up six times reaches Show incomplete sets)"
nosan "$T"
fi

if want 33; then
echo "== 33. shelf tabs: Internal and Network apart, L1 / R1 between them, the last tab kept, Square on Network scans again; L2 / R2 skip 10"
T=$(newroot t33)
mkdir -p "$T/share"
addset ponpoko "$T/root/roms"
addset pacman "$T/share"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;220:$R1;222:0;300:$SQUARE;302:0;380:$L1;382:0;420:$OPTIONS;422:0;430:$CROSS;432:0" "200,260,400")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "tab_on $T/dump/flip00200.ppm Internal" "the shelf opens on the Internal tab"
expect "tab_on $T/dump/flip00260.ppm Network" "R1 goes to the Network tab"
expect "tab_on $T/dump/flip00400.ppm Internal" "L1 comes back"
expect "grep -q '\[shelf\] tab Network: 2 game(s)' $T/root/logs/boot.log" "the Network tab holds the sets on the share (Pac-Man and its parent)"
expect "grep -q '\[shelf\] tab Internal: 1 game(s)' $T/root/logs/boot.log" "and the Internal tab only the console's"
expect "grep -q '\[shelf\] network tab: scan again\$' $T/root/logs/boot.log" "Square on the Network tab scans again"
expect "[ \$(grep -c '\[games\] 3 archive(s)' $T/root/logs/boot.log) -ge 2 ]" "and the scan found the sets again"
expect "grep -q 'last_tab=0' $T/root/fbneo-ps5.ini" "the tab left on is kept (Internal)"
nosan "$T"
T=$(newroot t33b)
mkdir -p "$T/share"
addset ponpoko "$T/root/roms"
addset pacman "$T/share"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
echo "last_tab=2" >>"$T/root/fbneo-ps5.ini"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;300:$OPTIONS;302:0;310:$CROSS;312:0" "250")
expect "[ $rc = 0 ] && tab_on $T/dump/flip00250.ppm Network" "with last_tab=2 and a share set up the shelf opens on Network"
expect "grep -q 'last_tab=2' $T/root/fbneo-ps5.ini" "and keeps the tab on quit"
nosan "$T"
T=$(newroot t33c)
addset ponpoko "$T/root/roms"
echo "last_tab=2" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;60:$R1;62:0;70:$SQUARE;72:0;90:$L1;92:0;120:$OPTIONS;122:0;130:$CROSS;132:0" "40,80,110")
expect "[ $rc = 0 ] && tab_on $T/dump/flip00040.ppm Internal" "last_tab=2 without a share set up opens on the games instead"
expect "tab_on $T/dump/flip00080.ppm Network && grep -q '\[shelf\] tab Network: 0 game(s)' $T/root/logs/boot.log" "R1 shows the empty Network tab"
expect "grep -q '\[shelf\] network tab: scan again\$' $T/root/logs/boot.log" "Square on it scans again, with no share to ask"
expect "tab_on $T/dump/flip00110.ppm Internal && grep -q 'last_tab=0' $T/root/fbneo-ps5.ini" "L1 goes back and the tab is kept"
nosan "$T"
T=$(newroot t33d)
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DIR="$T/nothing" run "$T" "0:0;150:$SQUARE;152:0;330:$OPTIONS;332:0;340:$CROSS;342:0" "100")
expect "[ $rc = 0 ] && tab_on $T/dump/flip00100.ppm Network" "a share that is down leaves a shelf with no games on the Network tab"
expect "grep -q '\[shelf\] network tab: scan again, reconnecting' $T/root/logs/boot.log" "Square connects it again"
expect "[ \$(grep -c 'The folder games is not on 10.0.0.5' $T/root/logs/boot.log) -ge 2 ]" "and says why each time"
nosan "$T"
# the letters (Up / Down) and the makers (L3 / R3) work inside the storage tab; L2 / R2 skip 10 games (L1 / R1 did
# before 2.0): R2 from Pac-Man (the first of P: Pac-Man, Ponpoko, Puck Man) goes to Puck Man, the last
T=$(newroot t33e)
mkdir -p "$T/share"
addset pacman "$T/root/roms"
addset ponpoko "$T/root/roms"
mkset 1942
addset 1942 "$T/share"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
# (back to the shelf from a game: the pause menu, Up twice, Cross)
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=900 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;150:$R2;152:0;170:$CROSS;172:0;230:$L3R3;232:0;240:$UP;242:0;246:$UP;248:0;256:$CROSS;258:0;320:$R1;322:0;340:$R3;342:0;380:$CROSS;382:0;$(QUITAT 480)" "")
expect "[ $rc = 0 ] && grep -q 'loading .*/roms/puckman.zip' $T/root/logs/boot.log" "R2 skips ahead (Pac-Man -> Puck Man, the last of three)"
expect "grep -q '\[shelf\] tab Network, Capcom, #: 1 game(s)' $T/root/logs/boot.log && grep -q 'loading /smb/10.0.0.5/games/1942.zip' $T/root/logs/boot.log" "on the Network tab, R3 shows its maker (Capcom), whose game runs"
nosan "$T"
fi

# ---- 2.3 (fbneo-ps5#5): favorites on the shelf (group 50: 45 and up are Daytona USA's) ------------------------------
if want 50; then
echo "== 50. favorites (2.3, fbneo-ps5#5): Circle adds and removes, the star, Favorites after All games, its letters, the file"
# gold pixels (the star's colour, 255 204 64) in a box of a dump: count >= $6 (or, with $6 = 0, none)
gold50() { python3 - "$@" <<'PY'
import sys
from PIL import Image
a = Image.open(sys.argv[1]).convert('RGB')
x0, y0, x1, y1, want = map(int, sys.argv[2:7])
n = sum(1 for y in range(y0, y1) for x in range(x0, x1)
        if all(abs(c - g) <= 2 for c, g in zip(a.getpixel((x, y)), (255, 204, 64))))
sys.exit(0 if (n >= want if want > 0 else n == 0) else 1)
PY
}
# SHOTS=<dir> saves the screens (221-*.png)
shot50() { [ -n "${SHOTS:-}" ] && [ -f "$1" ] && mkdir -p "$SHOTS" && python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).save(sys.argv[2])" "$1" "$SHOTS/$2"; }
toast50() { python3 -c "import sys; from PIL import Image; sys.exit(0 if Image.open(sys.argv[1]).convert('RGB').getpixel((960, 710)) == (150, 125, 255) else 1)" "$1"; }
FAVS='\[favs\]'
# a. letters: # (1942), P (Pac-Man, Ponpoko, Puck Man); makers: All games, Capcom (1942), Classics (the rest)
T=$(newroot t50)
addset pacman "$T/root/roms"
addset ponpoko "$T/root/roms"
mkset 1942
addset 1942 "$T/root/roms"
P="0:0;30:$CIRCLE;32:0;40:$DOWN;42:0;50:$CIRCLE;52:0;60:$RIGHT;62:0;70:$CIRCLE;72:0;80:$R3;82:0;100:$UP;102:0;110:$DOWN;112:0"
P="$P;120:$CIRCLE;122:0;130:$CIRCLE;132:0;140:$CIRCLE;142:0;150:$DOWN;152:0;160:$CIRCLE;162:0;170:$R3;172:0;180:$CROSS;182:0;$(QUITAT 280)"
rc=$(run "$T" "$P" "25,35,45,95,125")
B=$T/root/logs/boot.log
F=$T/root/favorites.txt
expect "[ $rc = 0 ] && grep -q \"$FAVS no $F yet: no favorites\" $B" "no favorites.txt at first: no favorites (logged)"
expect "grep -q '\[shelf\] 1942: favorite; tab Internal, All games, #: 1 game(s); message: Added to favorites' $B" "Circle on 1942: a favorite, said on the screen"
expect "[ \"\$(grep -o 'favorites.txt: [0-9]* favorite(s)' $B | grep -o '[0-9]* fav' | tr -dc '0-9\n' | tr '\n' ' ')\" = '1 2 3 2 1 0 1 ' ]" "every change written at once: 1, 2, 3 favorites, then 2, 1, 0, 1"
expect "[ \"\$(cat $F)\" = pacman ] && [ ! -e $F.tmp ]" "favorites.txt: one set name a line (pacman, the one left), no .tmp left"
expect "grep -q '\[shelf\] tab Internal, Favorites, P: 2 game(s)' $B" "R3 from All games: Favorites (the maker after All games), on the P favorites (Pac-Man, Ponpoko)"
expect "grep -q '\[shelf\] tab Internal, Favorites, #: 1 game(s)' $B && [ \$(grep -c '\[shelf\] tab Internal, Favorites, P: 2 game(s)' $B) = 2 ]" "the letter tabs in Favorites: Up to # (1942), Down back to P"
expect "grep -q '\[shelf\] pacman: not a favorite; tab Internal, Favorites, P: 1 game(s); message: Removed from favorites' $B" "Circle in Favorites takes the game out; the view goes on with the others"
expect "grep -q '\[shelf\] ponpoko: not a favorite; tab Internal, Favorites, #: 1 game(s)' $B" "the last favorite under a letter gone: the nearest letter that has one (#)"
expect "grep -q '\[shelf\] 1942: not a favorite; tab Internal, All games, #: 1 game(s)' $B" "the last favorite gone: back to All games"
expect "grep -q '\[shelf\] pacman: favorite; tab Internal, All games, P: 3 game(s)' $B && grep -q 'loading .*/roms/pacman.zip' $B" "... the selection kept (Down, Circle on Pac-Man); R3, Cross starts it from Favorites"
expect "grep -q 'shelf_family=13' $T/root/fbneo-ps5.ini" "Favorites remembered as the maker (shelf_family=13)"
expect "gold50 $T/dump/flip00035.ppm 500 100 1420 300 60 && gold50 $T/dump/flip00035.ppm 0 870 1920 920 10" "a favorite: a star on its card and on its info line"
expect "gold50 $T/dump/flip00025.ppm 0 0 1920 1080 0 && gold50 $T/dump/flip00045.ppm 0 0 1920 1080 0" "no star on a game that isn't one"
expect "toast50 $T/dump/flip00035.ppm && toast50 $T/dump/flip00125.ppm && ! toast50 $T/dump/flip00025.ppm" "the message box over the shelf (added, removed), none before"
expect "grep -q '\[shelf\] hint (size 3): .*Play.*Favorite.*Browse.*Quit\$' $B" "the hint line names Circle (Favorite), whole, at 2.2's size (closer together)"
nosan "$T"
shot50 "$T/dump/flip00035.ppm" 221-shelf-favorite.png
shot50 "$T/dump/flip00095.ppm" 221-favorites-view.png
shot50 "$T/dump/flip00125.ppm" 221-removed.png
# b. after a restart: read back, Favorites shown as it was left
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 40)" "30")
expect "[ $rc = 0 ] && grep -q \"$FAVS $F: 1 favorite(s)\" $B && grep -q '\[shelf\] tab Internal: 4 game(s) (Favorites, P: 1)' $B" "after a restart: favorites.txt read, the shelf opens on Favorites"
expect "gold50 $T/dump/flip00030.ppm 500 100 1420 300 60" "... its game starred"
nosan "$T"
# c. one list for every storage tab (a USB stand-in folder), names of sets that aren't there kept
T=$(newroot t50b)
U=$T/usb
mkdir -p "$U"
addset ponpoko "$T/root/roms"
addset pacman "$U"
printf 'mslugx\npacman\n' >"$T/root/favorites.txt"
echo "shelf_family=13" >>"$T/root/fbneo-ps5.ini"
rc=$(FBNEO_HOST_USB_ROOT=$U run "$T" "0:0;30:$R1;32:0;40:$CIRCLE;42:0;50:$CIRCLE;52:0;60:$L1;62:0;70:$CIRCLE;72:0;$(SHELFQUIT_AT 90)" "")
B=$T/root/logs/boot.log
F=$T/root/favorites.txt
expect "[ $rc = 0 ] && grep -q '\[shelf\] tab Internal: 1 game(s) (All games, P: 1)' $B && grep -q '\[shelf\] tab USB: 2 game(s) (Favorites, P: 1)' $B" "Internal has no favorite (All games); on USB, Pac-Man is one (Favorites)"
expect "grep -q '\[shelf\] pacman: not a favorite; tab USB, All games, P: 2 game(s)' $B && grep -q '\[shelf\] pacman: favorite; tab USB, All games, P: 2 game(s)' $B" "the USB tab's last favorite taken out (All games), and back"
expect "grep -q '\[shelf\] ponpoko: favorite; tab Internal, All games, P: 1 game(s)' $B" "Ponpoko on Internal added"
expect "[ \"\$(cat $F | tr '\n' ' ')\" = 'mslugx pacman ponpoko ' ]" "one file for every tab; mslugx (no such set here) kept, in its place"
nosan "$T"
# the sets change drives: their favorites follow them
mv "$T/root/roms/ponpoko.zip" "$U/"
mv "$U/pacman.zip" "$U/puckman.zip" "$T/root/roms/"
echo "shelf_family=13" >>"$T/root/fbneo-ps5.ini"
rc=$(FBNEO_HOST_USB_ROOT=$U run "$T" "0:0;30:$R1;32:0;$(SHELFQUIT_AT 50)" "")
expect "[ $rc = 0 ] && grep -q '\[shelf\] tab Internal: 2 game(s) (Favorites, P: 1)' $B && grep -q '\[shelf\] tab USB: 1 game(s) (Favorites, P: 1)' $B" "Pac-Man now on Internal, Ponpoko on USB: still favorites, on their new tabs"
nosan "$T"
# d. the file written whole and renamed over the old one; one that can't be written stays as it was, and says so
T=$(newroot t50c)
addset ponpoko "$T/root/roms"
F=$T/root/favorites.txt
printf 'pacman\n' >"$F"
ino=$(stat -c %i "$F")
mkdir "$F.tmp"
rc=$(run "$T" "0:0;30:$CIRCLE;32:0;$(SHELFQUIT_AT 50)" "")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q \"$FAVS can't write $F.tmp\" $B && grep -q 'message: Could not save the favorites.' $B && [ \"\$(cat $F)\" = pacman ] && [ \$(stat -c %i $F) = $ino ]" "the .tmp can't be made: favorites.txt untouched, the screen says so"
rmdir "$F.tmp"
rc=$(run "$T" "0:0;30:$CIRCLE;32:0;$(SHELFQUIT_AT 50)" "")
expect "[ $rc = 0 ] && [ \"\$(cat $F | tr '\n' ' ')\" = 'pacman ponpoko ' ] && [ \$(stat -c %i $F) != $ino ] && [ ! -e $F.tmp ]" "written to favorites.txt.tmp, then renamed over it (a new file), no .tmp left"
nosan "$T"
rm -f "$F" && mkdir "$F"
rc=$(run "$T" "0:0;30:$CIRCLE;32:0;$(SHELFQUIT_AT 50)" "")
expect "[ $rc = 0 ] && grep -q \"$FAVS read error in $F: 0 favorite(s) read\" $B && grep -q \"$FAVS $F was not read whole: not written\" $B && grep -q 'message: Could not save the favorites.' $B && [ -d $F ]" "a favorites.txt that can't be read: no favorites (logged), not written, the shelf goes on"
nosan "$T"
# (2.3 review) a read error in the middle of the file: what was read is shown, and Circle doesn't write the part read
# over the player's list (it says the change wasn't saved)
rmdir "$F" && printf 'pacman\nponpoko\n1942\n' >"$F"
rc=$(FBNEO_HOST_FAVS_EIO=1 run "$T" "0:0;30:$CIRCLE;32:0;$(SHELFQUIT_AT 50)" "")
expect "[ $rc = 0 ] && grep -q \"$FAVS read error in $F: 1 favorite(s) read, and the file is left as it is\" $B && grep -q 'message: Could not save the favorites.' $B && [ \"\$(cat $F | tr '\n' ' ')\" = 'pacman ponpoko 1942 ' ]" "a read error mid-file: Circle doesn't overwrite the list with the part read"
nosan "$T"
# e. German: the message, the hint, the Favorites tab translated
T=$(newroot t50de)
echo "language=4" >>"$T/root/fbneo-ps5.ini"
addset ponpoko "$T/root/roms"
rm -f $T/missing.txt
rc=$(FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T" "0:0;30:$CIRCLE;32:0;40:$R3;42:0;60:$CIRCLE;62:0;$(SHELFQUIT_AT 80)" "35,50")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q 'message: Zu den Favoriten hinzugefügt' $B && grep -q 'message: Aus den Favoriten entfernt' $B" "German: Zu den Favoriten hinzugefügt / Aus den Favoriten entfernt"
expect "grep -q '\[shelf\] hint (size [23]): .*Spielen.*Favorit.*Blättern.*Beenden\$' $B" "German: the hint line names Circle (Favorit), whole"
expect "grep -q '\[shelf\] tab Internal, Favorites, P: 1 game(s)' $B && ! grep -qi 'favori' $T/missing.txt 2>/dev/null" "German: Favorites (Favoriten) translated wherever it shows"
nosan "$T"
shot50 "$T/dump/flip00050.ppm" 221-de-favoriten.png
fi

# ---- 7-Zip (2.0): ROM sets in a .7z (frontend/fe_7z.cpp on FBNeo's lib7z); the archives are tests/7z/ ----------------
if want 34; then
echo "== 34. 7z: the reader on every kind of archive; a .7z set listed, checked, started and running; a .7z on a share; what is refused, and why"
SZ_OUT=$(ASAN_OPTIONS=detect_leaks=1 timeout 120 "$PWD/build/host/test-7z" "$PWD/tests/7z" 2>&1)
SZ_RC=$?
echo "$SZ_OUT" | tail -3 | sed 's/^/  /'
expect "[ $SZ_RC = 0 ]" "the 7z reader: LZMA, LZMA2, PPMd, BCJ, Delta, a solid block read as a set's ROMs; empty, truncated, corrupt, BZip2, AES, a PPMd model or a block too big: every check passes"
expect "! echo \"\$SZ_OUT\" | grep -q 'runtime error\|Sanitizer'" "no sanitizer reports"
# a. Pac-Man as a .7z (its parent puckman.zip beside it): listed and checked like a zip, started from the shelf, runs
T=$(newroot t34)
cp tests/7z/pacman.7z "$T/root/roms/"
cp "$SETS/pacman/puckman.zip" "$T/root/roms/"
rc=$(MAXFLIPS=600 run "$T" "0:0;40:$CROSS;42:0;150:$UP;190:0;$(QUITAT 300)" "120,170")
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[games\] 2 archive(s): 2 arcade set(s) (2 complete, 2 checked now), .* 1 .7z, 0 on network shares' $T/root/logs/boot.log && grep -q 'roms/pacman.7z -> \"Pac-Man (Midway)\"' $T/root/logs/boot.log" "the .7z set is named and checked as a zip is"
expect "grep -q '^pacman	pacman.7z:' $T/root/config/romcheck.txt" "its check is kept (the signature says .7z)"
expect "grep -q 'loading .*/roms/pacman.7z' $T/root/logs/boot.log && grep -q 'running pacman \"Pac-Man (Midway)\"' $T/root/logs/boot.log" "Cross starts the set from the .7z"
expect "$CHECK $T/dump/flip00120.ppm 960 540 red >/dev/null && $CHECK $T/dump/flip00170.ppm 960 540 green >/dev/null" "and it runs (red; Up: green)"
nosan "$T"
# b. a Neo Geo clone as a .7z on a share, its parent and the BIOS as zips on the same share: checked in the background,
# started from the share
T=$(newroot t34b)
mkdir -p "$T/share"
cp tests/7z/bstarsh.7z "$T/share/"
cp "$SETS/bstarsh/bstars.zip" "$SETS/bstarsh/neogeo.zip" "$T/share/"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=600 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;196:$RIGHT;198:0;200:$CROSS;202:0;$(QUITAT 350)" "")
expect "[ $rc = 0 ] && grep -q '1 .7z, 3 on network shares' $T/root/logs/boot.log && grep -q 'network check pass: [0-9]* set(s) checked\$' $T/root/logs/boot.log" "listed and checked in the background"
expect "grep -q '^bstarsh	bstarsh.7z:' $T/root/config/romcheck.txt" "its check is kept"
expect "grep -q 'loading /smb/10.0.0.5/games/bstarsh.7z' $T/root/logs/boot.log && grep -q 'running bstarsh \"Baseball Stars Professional (NGH-002)\"' $T/root/logs/boot.log" "it starts from the share"
nosan "$T"
# c. what can't be started, and the screen says why: an encrypted set (its names are readable: it is listed), a set in a
# solid block over 512 MiB (listed: its directory is complete); in one folder a set's .zip is used, not its .7z
T=$(newroot t34c)
cp tests/7z/ponpoko.7z "$T/root/roms/"
cp tests/7z/puckmanbb.7z "$T/root/roms/puckman.7z"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 60)" "")
expect "[ $rc = 0 ] && grep -q '2 archive(s): 2 arcade set(s) (2 complete' $T/root/logs/boot.log" "both are listed (their directories hold every ROM)"
rc=$(MAXFLIPS=300 run "$T" "0:0;60:$CROSS;62:0" "50" "$T/root/roms/ponpoko.7z")
expect "grep -q 'could not start ponpoko.7z: FBNeo PS5 could not unpack ponpoko.7z. The archive is encrypted.' $T/root/logs/boot.log && [ -f $T/dump/flip00050.ppm ]" "ponpoko.7z: not started; the screen says it is encrypted"
nosan "$T"
rc=$(MAXFLIPS=300 run "$T" "0:0;60:$CROSS;62:0" "50" "$T/root/roms/puckman.7z")
expect "grep -q 'could not start puckman.7z: FBNeo PS5 could not unpack puckman.7z. The solid block it is packed in is too big (512 MiB at most)' $T/root/logs/boot.log && grep -q 'puckman.7z: can.t unpack .* (too big)' $T/root/logs/boot.log" "puckman.7z (a 513 MiB block): refused before anything is decoded, the screen says why"
nosan "$T"
addset ponpoko "$T/root/roms"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 60)" "")
expect "[ $rc = 0 ] && grep -q 'roms/ponpoko.zip -> \"Ponpoko\"' $T/root/logs/boot.log && ! grep -q 'roms/ponpoko.7z ->' $T/root/logs/boot.log" "ponpoko.zip beside ponpoko.7z: the zip is the one used"
nosan "$T"
fi

if want 35; then
echo "== 35. the background check after a share drops or reconnects; a zip directory cut by a read error; a cancel; .7z blocks let go"
# FBNEO_HOST_NETFS_CONNECT_MS: every connect takes that long; FBNEO_HOST_NETFS_DOWN: a server that never answers;
# FBNEO_HOST_NETFS_EIO_RANGE: the reads of some bytes of a file fail
# a. Square on the Network tab with one share down (10.0.0.6) while the pass reads (2 s a read): the shares connect
# again (3 s each), the library is scanned meanwhile without the share; the sets still queued are not checked against
# that (no archive found) and kept as incomplete: they are checked once the share is back, and found complete
T=$(newroot t35a)
mkdir -p "$T/share"
addset pacman "$T/share"
printf 'smb://10.0.0.5/games\nsmb://10.0.0.6/games\n' >"$T/root/shares.txt"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DELAY_MS=2000 FBNEO_HOST_NETFS_CONNECT_MS=3000 FBNEO_HOST_NETFS_DOWN=10.0.0.6 MAXFLIPS=1500 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;280:$SQUARE;282:0;$(SHELFQUIT_AT 1400)" "")
expect "[ $rc = 0 ] && grep -q 'network tab: scan again, reconnecting' $T/root/logs/boot.log" "Square while the pass reads: the shares connect again"
expect "grep -q '^puckman	[^	]*	0\$' $T/root/config/romcheck.txt && grep -q '^pacman	[^	]*	0\$' $T/root/config/romcheck.txt" "both sets kept as complete (none kept as incomplete while the share was away)"
expect "grep -q '(2 complete, 0 checked now)' $T/root/logs/boot.log" "and listed complete once the share is back"
nosan "$T"
# b. Settings > Network shares > Connect again while the pass reads: the pass goes on once the share has answered (it
# no longer gives the sets up as unreadable for the rest of the visit)
T=$(newroot t35b)
mkdir -p "$T/share"
addset pacman "$T/share"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
pad="0:0"; f=200
key() { pad="$pad;$f:$1;$((f + 2)):0"; f=$((f + ${2:-8})); }
key $TRIANGLE 20; for i in $(seq 1 5); do key $UP; done; key $CROSS 30; key $DOWN; key $DOWN; key $CROSS 30; key $CIRCLE 20; key $CIRCLE 20
pad="$pad;$(SHELFQUIT_AT 1300)"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_DELAY_MS=2000 FBNEO_HOST_NETFS_CONNECT_MS=2000 MAXFLIPS=1400 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "$pad" "")
expect "[ $rc = 0 ] && grep -q '^puckman	[^	]*	0\$' $T/root/config/romcheck.txt && grep -q '^pacman	[^	]*	0\$' $T/root/config/romcheck.txt" "Connect again in Settings: both sets are checked once the share is back"
expect "grep -q '(2 complete, 0 checked now)' $T/root/logs/boot.log" "and listed complete in the same visit of the shelf"
nosan "$T"
# c. a zip whose directory sits across netfs's second block (512 KiB - 1 MiB), whose reads fail: a read error, not a
# zip with no ROMs; nothing kept, and the next start (no error) finds the set complete
T=$(newroot t35c)
mkdir -p "$T/share"
cp "$SETS/pacman/puckman.zip" "$T/share/"
python3 - "$SETS/pacman/pacman.zip" "$T/share/pacman.zip" <<'PY'
import sys, zipfile
src = zipfile.ZipFile(sys.argv[1])
with zipfile.ZipFile(sys.argv[2], 'w', zipfile.ZIP_STORED) as z:
    z.writestr('padding.bin', b'\x55' * (700 * 1024))
    for i in src.infolist():
        z.writestr(i.filename, src.read(i.filename))
    for n in range(8000):
        z.writestr('e%05d' % n, b'')
PY
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
cdir=$(python3 -c "import sys,zipfile; z=zipfile.ZipFile(sys.argv[1]); print(z.start_dir)" "$T/share/pacman.zip")
expect "[ $cdir -gt 524288 ] && [ $cdir -lt 1048576 ] && [ \$(stat -c %s $T/share/pacman.zip) -gt 1100000 ]" "the test zip: its directory starts in the second block, its end record in the third"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_NETFS_EIO_RANGE=pacman.zip:524288-1048575 MAXFLIPS=400 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;$(SHELFQUIT_AT 300)" "")
expect "[ $rc = 0 ] && grep -q 'pacman.zip: its directory could not be read to the end' $T/root/logs/boot.log && grep -q '\[games\] pacman: an archive could not be read (pacman.zip)' $T/root/logs/boot.log" "the directory's read error is a read error"
expect "! grep -q '^pacman	' $T/root/config/romcheck.txt" "and nothing is kept for the set"
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=400 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;$(SHELFQUIT_AT 300)" "")
expect "[ $rc = 0 ] && grep -q '^pacman	[^	]*	0\$' $T/root/config/romcheck.txt" "the next start: the set is checked again, complete"
nosan "$T"
# d. the check's cancel flag (NetCheck stopping): a zip's and a .7z's directory not read, a read error, not ROMs missing
T=$(newroot t35d)
cp "$SETS/pacman/puckman.zip" "$T/root/roms/" && cp tests/7z/pacman.7z "$T/root/roms/"
o1=$(ASAN_OPTIONS=detect_leaks=0 "$HEADLESS" check "$T/root/roms" pacman 2>/dev/null)
o2=$(ASAN_OPTIONS=detect_leaks=0 "$HEADLESS" check "$T/root/roms" pacman --cancelled 2>/dev/null)
expect "echo '$o1' | grep -q '^missing 0 read_error 0 stamps pacman.7z:[0-9]*:[0-9]*;puckman:[0-9]*:[0-9]*;'" "the check: complete, each archive's size and date ($o1)"
expect "echo '$o2' | grep -q 'read_error 1'" "cancelled: a read error ($o2)"
# e. a .7z set (its parent a .7z too, nothing read from it: the set's archive has every ROM): an archive lets go of its
# decoded block once the essential ROMs the driver needs from it are read, before the driver has started
T=$(newroot t35e)
cp tests/7z/pacman.7z tests/7z/puckman.7z "$T/root/roms/"
rc=$(MAXFLIPS=300 run "$T" "0:0;$(QUITAT 120)" "" "$T/root/roms/pacman.7z")
expect "[ $rc = 0 ] && grep -q 'running pacman' $T/root/logs/boot.log && awk '/pacman.7z: every ROM read from it, its block .* let go/{n++} /\[burn\] running pacman/{exit !(n == 1)}' $T/root/logs/boot.log" "pacman.7z lets go of its block once its ROMs are read, before the driver has started"
nosan "$T"
fi

if want 36; then
echo "== 36. which arcade player each controller plays (2.1, fbneo-ps5#3): general and per game, swaps, the pause menu on controller 1"
mkset ssriders     # Sunset Riders (4 Players ver EAC): four players, each with a coin
mkset ssridersebd  # its clone, the 2 Players ver EBD
# a. one controller on Player 2 (the 2-player editions): Ponpoko, controller_1=2 in fbneo-ps5.ini; a second signed-in user
# (FBNEO_HOST_PADS=2) whose L3 + R3 opens nothing; controller 1's Up, coin (touchpad), start (OPTIONS) and Cross reach
# player 2 (the test program, player 1's joystick, stays red); its L3 + R3 still opens the pause menu (quit)
T=$(newroot t36a)
addset ponpoko "$T/root/roms"
echo "controller_1=2" >>"$T/root/fbneo-ps5.ini"
rc=$(FBNEO_HOST_PADS=2 FBNEO_HOST_PAD2="0:0;60:$L3R3;62:0" run "$T" "0:0;100:$UP;140:0;160:$TOUCH;170:0;180:$OPTIONS;190:0;200:$CROSS;210:0;$(QUITAT 240)" "30,90,130" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q '\[emu\] game closed' $T/root/logs/boot.log" "exit code 0: the pause menu opened from controller 1, which plays player 2 (got $rc)"
expect "grep -q 'players (general layout): controller 1=player 2 controller 2=player 1 controller 3=player 3 controller 4=player 4' $T/root/logs/boot.log" "controller 1 on player 2; controller 2 got player 1 (a swap)"
expect "grep -q 'inputs the game got: player 1 nothing, player 2 up coin start\$' $T/root/logs/boot.log" "controller 1's stick, coin and start reached player 2, nothing player 1"
expect "$CHECK $T/dump/flip00130.ppm 960 540 red >/dev/null" "Up on controller 1 is not player 1's joystick (red)"
expect "$CHECK $T/dump/flip00090.ppm 960 540 red >/dev/null" "controller 2's L3 + R3 opened no pause menu (the game, red)"
expect "grep -q '\[emu\] message: Controller 1: Player 2,  Controller 2: Player 1' $T/root/logs/boot.log" "the message at start says who plays whom"
# the message, bottom left (white text in a box from x 40, y 980): white pixels there
white=$(python3 - $T/dump/flip00030.ppm <<'PY'
import sys
d = open(sys.argv[1], 'rb').read().split(b'\n', 3)
w = int(d[1].split()[0]); px = d[3]
print(sum(1 for y in range(985, 1035) for x in range(50, 700)
          if min(px[(y * w + x) * 3:(y * w + x) * 3 + 3]) > 200))
PY
)
expect "[ \"\${white:-0}\" -gt 500 ]" "the message is on the screen, bottom left (${white:-0} white pixels)"
nosan "$T"
# b. Sunset Riders, two controllers swapped from the pause menu's Settings (Controller 1, Right: Player 2; controller 2
# gets Player 1): kept for this game (config/ssriders.btn); fbneo-ps5.ini keeps controller N = player N
T=$(newroot t36b)
addset ssriders "$T/root/roms"
P2="0:0;300:$LEFT;340:0;350:$CIRCLE;360:0"
rc=$(FBNEO_HOST_PADS=2 FBNEO_HOST_PAD2="$P2" run "$T" "0:0;$(PAUSE_SETTINGS 30 23 $RIGHT);300:$UP;340:0;$(QUITAT 400)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q '^controller_1=2\$' $T/root/config/ssriders.btn && grep -q '^controller_2=1\$' $T/root/config/ssriders.btn && grep -q '^controller_3=3\$' $T/root/config/ssriders.btn && grep -q '^controller_4=4\$' $T/root/config/ssriders.btn" "changed in the game: config/ssriders.btn has controller 1 on player 2, controller 2 on player 1"
expect "grep -q '^controller_1=1\$' $T/root/fbneo-ps5.ini && grep -q '^controller_2=2\$' $T/root/fbneo-ps5.ini" "the general setting (fbneo-ps5.ini) is unchanged"
expect "grep -q \"players (this game's layout): controller 1=player 2 controller 2=player 1 controller 3=player 3\" $T/root/logs/boot.log" "at once (logged)"
expect "grep -q 'inputs the game got: player 1 left fire2, player 2 up, player 3 nothing, player 4 nothing\$' $T/root/logs/boot.log" "controller 2's Left and Circle reached player 1, controller 1's Up player 2"
nosan "$T"
# c. the next start: its own file, the message
rc=$(FBNEO_HOST_PADS=2 MAXFLIPS=300 run "$T" "0:0;100:$UP;120:0;$(QUITAT 140)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q \"players (this game's layout): controller 1=player 2 controller 2=player 1\" $T/root/logs/boot.log && grep -q 'message: Controller 1: Player 2,  Controller 2: Player 1' $T/root/logs/boot.log" "the next start: this game's players, and the message"
# d. its clone (the 2-player edition) without a file of its own: the parent's players
cp "$SETS/ssridersebd/ssridersebd.zip" "$T/root/roms/"
rc=$(MAXFLIPS=300 run "$T" "0:0;100:$UP;120:0;$(QUITAT 140)" "" "$T/root/roms/ssridersebd.zip")
expect "[ $rc = 0 ] && grep -q 'running ssridersebd' $T/root/logs/boot.log && grep -q \"players (the parent set's layout): controller 1=player 2 controller 2=player 1\" $T/root/logs/boot.log" "the clone uses its parent's file: controller 1 on player 2"
expect "grep -q 'inputs the game got: player 1 nothing, player 2 up\$' $T/root/logs/boot.log" "the clone: controller 1's Up reached player 2"
expect "grep -q 'message: Controller 1: Player 2\$' $T/root/logs/boot.log" "one controller connected: the message names it alone"
# e. Default controls in the game (Settings, Down x27, Cross): the file removed, the general players back
rc=$(MAXFLIPS=400 run "$T" "0:0;$(PAUSE_SETTINGS 30 27 $CROSS);$(QUITAT 300)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && [ ! -f $T/root/config/ssriders.btn ] && grep -q 'players (general layout): controller 1=player 1 controller 2=player 2' $T/root/logs/boot.log" "Default controls: ssriders.btn removed, controller N plays player N again"
# f. a .btn from 2.0 (no controller_ keys): the general setting's players -- the default, then controller_1=3; controller 1
# set to player 3: its stick, button and coin reach player 3 alone
printf 'layout=1\n' >"$T/root/config/ssriders.btn"
rc=$(MAXFLIPS=300 run "$T" "0:0;$(QUITAT 140)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q \"players (general layout): controller 1=player 1 controller 2=player 2 controller 3=player 3 controller 4=player 4\" $T/root/logs/boot.log && ! grep -q 'message:' $T/root/logs/boot.log" "a 2.0 .btn without the keys: controller N = player N, no message"
echo "controller_1=3" >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=400 run "$T" "0:0;100:$UP;120:0;140:$TOUCH;150:0;160:$CROSS;170:0;$(QUITAT 200)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q \"players (general layout): controller 1=player 3 controller 2=player 2 controller 3=player 1 controller 4=player 4\" $T/root/logs/boot.log" "a 2.0 .btn follows the general setting (controller 1 on player 3; controller 3, which had it, on player 1)"
expect "grep -q 'inputs the game got: player 1 nothing, player 2 nothing, player 3 up coin fire1, player 4 nothing\$' $T/root/logs/boot.log" "controller 1 on player 3: Up, coin and button 1 reached player 3, not player 1"
nosan "$T"
# g. from the shelf's Settings (the general setting): Controller 1 Right (Player 2: controller 2 gets Player 1), Left
# (Player 1 back: controller 2 gets Player 2), Left (no player), Left (Player 4: controller 4, which had it, gets the
# lowest free one, Player 1); no game's file
T=$(newroot t36g)
P="0:0;30:$TRIANGLE;32:0"; t=40
for i in $(seq 1 23); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$RIGHT;$((t + 2)):0"; t=$((t + 8)); D1=$((t - 3))
for i in 1 2 3; do P="$P;$t:$LEFT;$((t + 2)):0"; t=$((t + 8)); done
D2=$((t - 3))
P="$P;$t:$CIRCLE;$((t + 2)):0;$(SHELFQUIT_AT $((t + 30)))"
rc=$(FBNEO_HOST_PADS=2 run "$T" "$P" "$D1,$D2")
expect "[ $rc = 0 ] && grep -q '^controller_1=4\$' $T/root/fbneo-ps5.ini && grep -q '^controller_2=2\$' $T/root/fbneo-ps5.ini && grep -q '^controller_3=3\$' $T/root/fbneo-ps5.ini && grep -q '^controller_4=1\$' $T/root/fbneo-ps5.ini" "the shelf's Settings: swaps, no player, then a player taken from a controller (it gets the free one)"
expect "[ -z \"\$(ls $T/root/config/*.btn 2>/dev/null)\" ]" "from the shelf: the general setting, no game's file"
expect "[ -f $T/dump/flip$(printf %05d $D1).ppm ] && [ -f $T/dump/flip$(printf %05d $D2).ppm ]" "the CONTROLLERS rows drawn (dumps $D1, $D2)"
# "Default controls" from the shelf: controller N = player N again
P="0:0;30:$TRIANGLE;32:0"; t=40
for i in $(seq 1 27); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$CROSS;$((t + 2)):0;$((t + 10)):$CIRCLE;$((t + 12)):0;$(SHELFQUIT_AT $((t + 40)))"
rc=$(run "$T" "$P" "")
expect "[ $rc = 0 ] && grep -q '^controller_1=1\$' $T/root/fbneo-ps5.ini && grep -q '^controller_4=4\$' $T/root/fbneo-ps5.ini && grep -q '^layout=0\$' $T/root/fbneo-ps5.ini" "Default controls from the shelf: controller N = player N, Auto"
# h. a hand-edited fbneo-ps5.ini with a player twice: the second controller gets the lowest free one
T=$(newroot t36h)
addset ponpoko "$T/root/roms"
printf 'controller_1=2\ncontroller_2=2\ncontroller_3=0\n' >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'players (general layout): controller 1=player 2 controller 2=player 1 controller 3=none controller 4=player 4' $T/root/logs/boot.log" "a player twice in fbneo-ps5.ini: fixed (controller 2 on player 1); 0 = no player"
nosan "$T"
fi

if want 37; then
echo "== 37. controllers and players, the review's fixes: one swap per step, players a game lacks, button changes, sign-outs, damaged values"
mkset ssriders
# a. Left / Right on a controller's row is one swap from the players as they were when the cursor came there: Right x5 on
# Controller 1 in Sunset Riders (four controllers): 2134, 3214, 4231, none 234, then 1234 again; nothing of its own kept
T=$(newroot t37a)
addset ssriders "$T/root/roms"
P="0:0;30:$L3R3;32:0"; t=40
for i in $(seq 1 9); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$CROSS;$((t + 2)):0"; t=$((t + 12))
for i in $(seq 1 23); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
for i in $(seq 1 5); do P="$P;$t:$RIGHT;$((t + 2)):0"; t=$((t + 8)); done
P="$P;$t:$CIRCLE;$((t + 2)):0;$((t + 10)):$CIRCLE;$((t + 12)):0;$(QUITAT $((t + 40)))"
rc=$(FBNEO_HOST_PADS=4 run "$T" "$P" "" "$T/root/roms/ssriders.zip")
seq=$(sed -n 's/.*\[emu\] players ([^)]*):\(.*\)/\1/p' $T/root/logs/boot.log | sed 's/ controller [0-9]=player / /g; s/ controller [0-9]=none/ -/g' | tr -d ' ' | tr '\n' ' ')
expect "[ $rc = 0 ] && [ \"$seq\" = '1234 2134 3214 4231 -234 1234 ' ]" "Right x5 on Controller 1: one swap a step, and back to where it started ($seq)"
expect "! grep -q '^controller_' $T/root/config/ssriders.btn" "back to the general players: ssriders.btn keeps no players of its own"
nosan "$T"
# b. a controller on a player the game doesn't have: the message says so (Ponpoko has 2 players), and with controller 1 on
# none it is shown too
T=$(newroot t37b)
addset ponpoko "$T/root/roms"
echo "controller_1=4" >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'message: Controller 1: Player 4 (not in this game).  This game has 2 players.\$' $T/root/logs/boot.log" "controller 1 on player 4 in a 2-player game: the message says so, and that the game has 2 players"
echo "controller_1=0" >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'message: Controller 1: no player\$' $T/root/logs/boot.log" "controller 1 on no player: the message says so"
# c. a button changed in a game keeps the game on the general players (no controller_ keys in its file); a file that had
# them keeps them
T=$(newroot t37c)
addset ponpoko "$T/root/roms"
echo "controller_1=2" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(PAUSE_SETTINGS 30 12 $RIGHT);$(QUITAT 300)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q '^btn_1=1\$' $T/root/config/ponpoko.btn && ! grep -q '^controller_' $T/root/config/ponpoko.btn" "a button changed in the game: ponpoko.btn has the buttons, not the players"
echo "controller_1=3" >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q \"players (general layout): controller 1=player 3 controller 2=player 1 controller 3=player 2\" $T/root/logs/boot.log" "so the game follows the general players when they change (controller 1 on player 3)"
printf 'layout=0\ncontroller_1=2\ncontroller_2=1\n' >"$T/root/config/ponpoko.btn"
rc=$(run "$T" "0:0;$(PAUSE_SETTINGS 30 12 $RIGHT);$(QUITAT 300)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q '^layout=3\$' $T/root/config/ponpoko.btn && grep -q '^controller_1=2\$' $T/root/config/ponpoko.btn && grep -q '^controller_2=1\$' $T/root/config/ponpoko.btn" "a file with players of its own keeps them after a button change"
nosan "$T"
# d. a user signs out during a game (three signed in, the second leaves): the third user's pad moves up to controller 2
# with its handle (not opened again and closed under it), the message says who plays whom again, and that pad's Up
# reaches player 2
T=$(newroot t37d)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_PADS=3 FBNEO_HOST_SIGNOUT="120:2" FBNEO_HOST_PAD3="0:0;420:$UP;700:0" MAXFLIPS=1200 run "$T" "0:0;$(QUITAT 760)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'user 10000003: its pad (handle 102) moves from slot 3 to slot 2' $T/root/logs/boot.log && grep -q 'user 10000002 signed out: its pad (handle 101) closed' $T/root/logs/boot.log" "the third user's pad moves to slot 2 with its handle; the second's is closed"
expect "! grep -q 'scePadReadState(102)' $T/root/logs/boot.log && ! grep -q 'scePadOpen 80920004' $T/root/logs/boot.log" "the moved pad is not opened twice, and keeps reading"
expect "grep -q 'the connected controllers changed (7 -> 3)' $T/root/logs/boot.log && grep -q 'message: Controller 1: Player 1,  Controller 2: Player 2\$' $T/root/logs/boot.log" "the connected controllers changed: the message says who plays whom"
expect "grep -q 'inputs the game got: player 1 nothing, player 2 up\$' $T/root/logs/boot.log" "the moved pad's Up reaches player 2"
nosan "$T"
# e. damaged controller_N values (empty, not a number): controller N plays player N; 0 alone is none
T=$(newroot t37e)
addset ponpoko "$T/root/roms"
printf 'controller_1=abc\ncontroller_2=\ncontroller_3=0\n' >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'players (general layout): controller 1=player 1 controller 2=player 2 controller 3=none controller 4=player 4' $T/root/logs/boot.log" "fbneo-ps5.ini: 'abc' and '' keep controller N on player N, '0' is none"
printf 'layout=0\ncontroller_1=x\ncontroller_2=1\n' >"$T/root/config/ponpoko.btn"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q \"players (this game's layout): controller 1=player 2 controller 2=player 1 controller 3=none\" $T/root/logs/boot.log" "a .btn's 'x' is ignored; the player it names (controller 2 on 1) goes first, controller 1 gets the free one"
nosan "$T"
# f. four controllers in a 2-player game, two of them on players it lacks: the message is wrapped onto lines, each
# controller whole, the player count said once, and it fits the screen in every language
mkset quizo  # Quiz Olympic: one player
T=$(newroot t37f)
addset ponpoko "$T/root/roms"
for L in 0 1 2 3 4; do
	printf 'shader=0\nlanguage=%s\ncontroller_1=3\ncontroller_2=4\ncontroller_3=1\ncontroller_4=2\n' $L >"$T/root/fbneo-ps5.ini"
	rm -f $T/dump/*.ppm
	rc=$(FBNEO_HOST_PADS=4 MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "30" "$T/root/roms/ponpoko.zip")
	cp $T/dump/flip00030.ppm $T/osd$L.ppm 2>/dev/null
	fit=$(python3 - $T/dump/flip00030.ppm <<'PY'
import sys
d = open(sys.argv[1], 'rb').read().split(b'\n', 3)
w, h = map(int, d[1].split()); px = d[3]
def white(x, y):
    o = (y * w + x) * 3
    return min(px[o:o + 3]) > 200
rows = [y for y in range(800, h) if any(white(x, y) for x in range(40, w, 2))]
right = max((x for y in rows for x in range(40, w) if white(x, y)), default=0)
bands = sum(1 for i, y in enumerate(rows) if i == 0 or y - rows[i - 1] > 8)
print(bands, right)
PY
)
	expect "[ $rc = 0 ] && [ \"\${fit%% *}\" -ge 2 ] && [ \"\${fit##* }\" -lt $((1920 - 40)) ] && grep -q 'message: ' $T/root/logs/boot.log && { [ $L != 0 ] || grep -q 'message: Controller 1: Player 3 (not in this game),  Controller 2: Player 4 (not in this game),  Controller 3: Player 1,  Controller 4: Player 2.  This game has 2 players.\$' $T/root/logs/boot.log; }" "language $L: the message on $(echo ${fit%% *}) lines, its widest $(echo ${fit##* }) px wide: it fits"
done
# a 1-player game: "This game has 1 player."
addset quizo "$T/root/roms"
printf 'shader=0\ncontroller_1=2\n' >"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/quizo.zip")
expect "[ $rc = 0 ] && grep -q 'message: Controller 1: Player 2 (not in this game).  This game has 1 player.\$' $T/root/logs/boot.log" "a 1-player game: 'This game has 1 player.'"
nosan "$T"
# g. a saved file edited by hand on one line (controller_4=1, every controller named): that line wins, and the controller
# that had player 1 gets the free one, player 4 (a swap), logged; the same in a .btn, over the general players
T=$(newroot t37g)
addset ponpoko "$T/root/roms"
printf 'controller_1=1\ncontroller_2=2\ncontroller_3=3\ncontroller_4=1\n' >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'players (general layout): controller 1=player 4 controller 2=player 2 controller 3=player 3 controller 4=player 1' $T/root/logs/boot.log && grep -q 'fbneo-ps5.ini: player 1 named twice: controller 1 plays player 4 instead' $T/root/logs/boot.log" "fbneo-ps5.ini with controller_4=1 edited in: controller 4 on player 1, controller 1 on player 4 (logged)"
printf 'shader=0\n' >"$T/root/fbneo-ps5.ini"
printf 'layout=0\ncontroller_1=1\ncontroller_2=1\ncontroller_3=3\ncontroller_4=4\n' >"$T/root/config/ponpoko.btn"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q \"players (this game's layout): controller 1=player 2 controller 2=player 1 controller 3=player 3\" $T/root/logs/boot.log && grep -q 'ponpoko.btn: player 1 named twice: controller 1 plays player 2 instead' $T/root/logs/boot.log" "a .btn with controller_2=1 edited in: controller 2 on player 1, controller 1 on player 2 (logged)"
nosan "$T"
fi

if want 38; then
echo "== 38. Choose players (2.1): each controller presses Cross in turn, from the pause menu or the shelf's Settings"
mkset ssriders
# the pause menu (L3 + R3) at frame $1, Down x5 to Choose players, Cross
CHOOSE_AT() { local t=$1 p="$1:$L3R3;$(($1 + 2)):0"; t=$((t + 10)); for i in $(seq 1 5); do p="$p;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done; echo "$p;$t:$CROSS;$((t + 2)):0"; }
# a. Sunset Riders, three controllers join in the order 3, 1, 2 (controller 2's Circle before it joins does nothing:
# only controller 1 leaves): controller 3 = Player 1, 1 = Player 2, 2 = Player 3, Player 4 nobody; the screen ends by
# itself (every connected controller in) and the game resumes; controller 2 still holds Cross then: it doesn't reach the
# game. Kept in ssriders.btn as its players only (layout=general: the buttons untouched); the inputs reach the players
T=$(newroot t38a)
addset ssriders "$T/root/roms"
P1="0:0;$(CHOOSE_AT 30);110:$CROSS;112:0;250:$LEFT;280:0;$(QUITAT 320)"
P2="0:0;105:$CIRCLE;107:0;120:$CROSS;200:0;250:$CIRCLE;280:0"
P3="0:0;100:$CROSS;102:0;250:$UP;280:0"
rc=$(FBNEO_HOST_PADS=3 FBNEO_HOST_PAD2="$P2" FBNEO_HOST_PAD3="$P3" run "$T" "$P1" "115" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q '\[players\] player 1: controller 3' $T/root/logs/boot.log && grep -q '\[players\] player 2: controller 1' $T/root/logs/boot.log && grep -q '\[players\] player 3: controller 2' $T/root/logs/boot.log && grep -q 'done (every connected controller joined)' $T/root/logs/boot.log" "joined in the order 3, 1, 2; it ended by itself"
expect "! grep -q '\[players\] cancelled' $T/root/logs/boot.log" "controller 2's Circle didn't cancel it"
expect "grep -q '^layout=general\$' $T/root/config/ssriders.btn && ! grep -q '^btn_' $T/root/config/ssriders.btn && grep -q '^controller_1=2\$' $T/root/config/ssriders.btn && grep -q '^controller_2=3\$' $T/root/config/ssriders.btn && grep -q '^controller_3=1\$' $T/root/config/ssriders.btn && grep -q '^controller_4=4\$' $T/root/config/ssriders.btn" "ssriders.btn: the players only, the buttons left on the general layout (controller 4, not connected: the player left, 4)"
expect "grep -q \"players (this game's layout): controller 1=player 2 controller 2=player 3 controller 3=player 1 controller 4=player 4\" $T/root/logs/boot.log && grep -q 'message: Controller 1: Player 2,  Controller 2: Player 3,  Controller 3: Player 1\$' $T/root/logs/boot.log" "in use at once, and the message says so as the game resumes"
expect "grep -q 'inputs the game got: player 1 up, player 2 left, player 3 fire2, player 4 nothing\$' $T/root/logs/boot.log" "controller 3's Up reached player 1, 1's Left player 2, 2's Circle player 3; 2's Cross, held from the screen, nothing"
expect "[ -f $T/dump/flip00115.ppm ]" "(the screen drawn)"
nosan "$T"
rc=$(FBNEO_HOST_PADS=3 MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q \"players (this game's layout): controller 1=player 2 controller 2=player 3 controller 3=player 1 controller 4=player 4\" $T/root/logs/boot.log && grep -q 'buttons (general layout)' $T/root/logs/boot.log" "the next start: its players, the general buttons"
# b. a controller pressing Cross twice is passed over; OPTIONS on controller 1 ends it now (controller 3 gets no player)
T=$(newroot t38b)
addset ssriders "$T/root/roms"
P1="0:0;$(CHOOSE_AT 30);100:$CROSS;102:0;110:$CROSS;112:0;140:$OPTIONS;142:0;$(QUITAT 260)"
rc=$(FBNEO_HOST_PADS=3 FBNEO_HOST_PAD2="0:0;120:$CROSS;122:0" run "$T" "$P1" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && [ \$(grep -c '\[players\] player [0-9]: controller 1' $T/root/logs/boot.log) = 1 ] && grep -q '\[players\] player 2: controller 2' $T/root/logs/boot.log && grep -q 'done (OPTIONS)' $T/root/logs/boot.log" "Cross twice on controller 1: one player; OPTIONS ends it"
expect "grep -q 'chosen: controller 1=1 controller 2=2 controller 3=0 controller 4=3' $T/root/logs/boot.log" "controller 3 (connected) didn't join: no player; controller 4 (not connected) gets the player left over"
nosan "$T"
# c. Square on controller 1 starts again
T=$(newroot t38c)
addset ssriders "$T/root/roms"
P1="0:0;$(CHOOSE_AT 30);110:$SQUARE;112:0;130:$CROSS;132:0;$(QUITAT 260)"
rc=$(FBNEO_HOST_PADS=2 FBNEO_HOST_PAD2="0:0;100:$CROSS;102:0;140:$CROSS;142:0" run "$T" "$P1" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q '\[players\] start again' $T/root/logs/boot.log && grep -q 'chosen: controller 1=1 controller 2=2 controller 3=3 controller 4=4' $T/root/logs/boot.log" "Square: start again (controller 2, first in, is player 2 after it)"
nosan "$T"
# d. Circle on controller 1 cancels: nothing changes, no file
T=$(newroot t38d)
addset ssriders "$T/root/roms"
P1="0:0;$(CHOOSE_AT 30);110:$CIRCLE;112:0;130:$CIRCLE;132:0;$(QUITAT 200)"
rc=$(FBNEO_HOST_PADS=3 FBNEO_HOST_PAD3="0:0;100:$CROSS;102:0" run "$T" "$P1" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q '\[players\] cancelled' $T/root/logs/boot.log && [ ! -f $T/root/config/ssriders.btn ] && ! grep -q 'chosen:' $T/root/logs/boot.log && [ \$(grep -c '\[emu\] players' $T/root/logs/boot.log) = 1 ]" "Circle: cancelled, nothing changed, no file"
nosan "$T"
# e. a 2-player game (Ponpoko) with three controllers: it ends after 2 (controllers 2 and 3); controller 1 on no player:
# the message says so
T=$(newroot t38e)
addset ponpoko "$T/root/roms"
rc=$(FBNEO_HOST_PADS=3 FBNEO_HOST_PAD2="0:0;100:$CROSS;102:0" FBNEO_HOST_PAD3="0:0;110:$CROSS;112:0" run "$T" "0:0;$(CHOOSE_AT 30);$(QUITAT 240)" "" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && grep -q 'choose players: 2 player(s)' $T/root/logs/boot.log && grep -q 'done (every player has a controller)' $T/root/logs/boot.log && grep -q 'chosen: controller 1=0 controller 2=1 controller 3=2 controller 4=3' $T/root/logs/boot.log" "a 2-player game: it ends once players 1 and 2 have controllers"
expect "grep -q 'message: Controller 1: no player,  Controller 2: Player 1,  Controller 3: Player 2\$' $T/root/logs/boot.log" "the message: controller 1 on no player"
nosan "$T"
# f. from the shelf's Settings (Choose players, Down x22): four players, the general setting (fbneo-ps5.ini)
T=$(newroot t38f)
P="0:0;30:$TRIANGLE;32:0"; t=40
for i in $(seq 1 22); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$CROSS;$((t + 2)):0"; D=$((t + 20)); P="$P;$((t + 40)):$CROSS;$((t + 42)):0"; t=$((t + 120))
P="$P;$t:$CIRCLE;$((t + 2)):0;$(SHELFQUIT_AT $((t + 30)))"
rc=$(FBNEO_HOST_PADS=2 FBNEO_HOST_PAD2="0:0;$((t - 100)):$CROSS;$((t - 98)):0" run "$T" "$P" "$D")
expect "[ $rc = 0 ] && grep -q 'choose players: 4 player(s)' $T/root/logs/boot.log && grep -q '^controller_1=2\$' $T/root/fbneo-ps5.ini && grep -q '^controller_2=1\$' $T/root/fbneo-ps5.ini && grep -q '^controller_3=3\$' $T/root/fbneo-ps5.ini && grep -q '^controller_4=4\$' $T/root/fbneo-ps5.ini" "from the shelf: fbneo-ps5.ini (controller 2 first: player 1); controllers 3 and 4, not connected, the players left (a user signing in later plays)"
expect "[ -z \"\$(ls $T/root/config/*.btn 2>/dev/null)\" ]" "no game's file"
# h. a user signs out during the screen (three signed in: controller 3 joins as player 1, controller 2 as player 2, then
# user 2 leaves and user 3's pad moves up to slot 2): user 3 keeps player 1; controller 1 joins as player 3
T=$(newroot t38h)
addset ssriders "$T/root/roms"
rc=$(FBNEO_HOST_REALTIME=1 FBNEO_HOST_PADS=3 FBNEO_HOST_SIGNOUT="130:2" FBNEO_HOST_PAD2="0:0;110:$CROSS;112:0" FBNEO_HOST_PAD3="0:0;100:$CROSS;102:0" MAXFLIPS=1200 run "$T" "0:0;$(CHOOSE_AT 30);400:$CROSS;402:0;$(QUITAT 600)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q 'user 10000003: its pad (handle 102) moves from slot 3 to slot 2' $T/root/logs/boot.log && grep -q 'chosen: controller 1=3 controller 2=1 controller 3=2 controller 4=4' $T/root/logs/boot.log" "user 3's pad moved to controller 2 keeps player 1; controller 1 is player 3"
nosan "$T"
# i. a read that fails for a moment (controller 2) doesn't end the screen before controller 2 joins
T=$(newroot t38i)
addset ssriders "$T/root/roms"
rc=$(FBNEO_HOST_PADS=2 FBNEO_HOST_PAD_DROP="2:105:112" FBNEO_HOST_PAD2="0:0;150:$CROSS;152:0" run "$T" "0:0;$(CHOOSE_AT 30);100:$CROSS;102:0;$(QUITAT 300)" "" "$T/root/roms/ssriders.zip")
expect "[ $rc = 0 ] && grep -q '\[players\] player 2: controller 2' $T/root/logs/boot.log && grep -q 'chosen: controller 1=1 controller 2=2 ' $T/root/logs/boot.log" "controller 2's reads failing a moment: the screen waits, controller 2 joins"
nosan "$T"
# j. a clone's Default controls when its parent's file has players only (layout=general + controller_N, as Choose players
# writes): the clone's file says layout=general, and it keeps the general players at the next start
T=$(newroot t38j)
addset ssriders "$T/root/roms"
cp "$SETS/ssridersebd/ssridersebd.zip" "$T/root/roms/" 2>/dev/null || { mkset ssridersebd; cp "$SETS/ssridersebd/ssridersebd.zip" "$T/root/roms/"; }
mkdir -p "$T/root/config" && printf 'layout=general\ncontroller_1=2\ncontroller_2=1\n' >"$T/root/config/ssriders.btn"
rc=$(MAXFLIPS=400 run "$T" "0:0;$(PAUSE_SETTINGS 30 27 $CROSS);$(QUITAT 300)" "" "$T/root/roms/ssridersebd.zip")
expect "[ $rc = 0 ] && grep -q \"players (the parent set's layout): controller 1=player 2\" $T/root/logs/boot.log && grep -q '^layout=general\$' $T/root/config/ssridersebd.btn" "the clone's Default controls: ssridersebd.btn says layout=general"
rc=$(MAXFLIPS=200 run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/ssridersebd.zip")
expect "[ $rc = 0 ] && grep -q 'players (general layout): controller 1=player 1 controller 2=player 2' $T/root/logs/boot.log" "and at the next start: the general players, not the parent's"
nosan "$T"
# g. the screen in every language, four controllers, one joined: drawn (dumps for a look), every text translated
for L in 0 1 2 3 4; do
	T=$(newroot t38g_$L)
	echo "language=$L" >>"$T/root/fbneo-ps5.ini"
	P="0:0;30:$TRIANGLE;32:0"; t=40
	for i in $(seq 1 22); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
	P="$P;$t:$CROSS;$((t + 2)):0"; D=$((t + 40)); P="$P;$((t + 50)):$CIRCLE;$((t + 52)):0;$((t + 70)):$CIRCLE;$((t + 72)):0;$(SHELFQUIT_AT $((t + 100)))"
	rc=$(FBNEO_HOST_PADS=4 FBNEO_HOST_PAD3="0:0;$((t + 20)):$CROSS;$((t + 22)):0" FBNEO_HOST_I18N_MISSING=$T/missing.txt run "$T" "$P" "$D")
	untr=$(grep -v 'ponpoko' $T/missing.txt 2>/dev/null | python3 - $PWD/frontend/fe_i18n.cpp <<'PY'
import re, sys
src = open(sys.argv[1], encoding='utf-8').read()
translated = set(re.findall(r'"((?:[^"\\]|\\.)*)"', src))
spec = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|h|ll|l|z)?[diouxXeEfgGcsp])')
formats = [re.compile('^' + ''.join('.*' if spec.fullmatch(part) else re.escape(part)
                                    for part in re.split('(' + spec.pattern + ')', f)) + '$', re.S)
           for f in translated if '%' in f]
for line in sys.stdin:
    t = line.rstrip('\n')
    if t in translated or not re.search('[A-Za-z]{2}', t) or any(f.match(t) for f in formats):
        continue
    print(t)
PY
)
	cp $T/dump/flip$(printf %05d $D).ppm $WORK/choose$L.ppm 2>/dev/null
	expect "[ $rc = 0 ] && grep -q '\[players\] player 1: controller 3' $T/root/logs/boot.log && grep -q '\[players\] cancelled' $T/root/logs/boot.log && [ -z \"$untr\" ]" "language $L: the screen drawn, every text translated ($untr)"
done
fi

if want 39; then
echo "== 39. the ROM DAT (fbneo-ps5#4): made again from the drivers built in, it is the committed dat/fbneo-ps5-arcade.dat"
DAT=dat/fbneo-ps5-arcade.dat
sh tools/make_dat.sh "$HEADLESS" "$WORK/dat.dat" 2>"$WORK/dat.err"; rc=$?
expect "[ $rc = 0 ] && cmp -s $WORK/dat.dat $DAT" "$DAT is up to date ($(cat $WORK/dat.err | tail -1); else: make dat)"
"$HEADLESS" list >"$WORK/dat-list.txt" 2>/dev/null
"$HEADLESS" roms sf2 >"$WORK/dat-sf2.txt" 2>/dev/null
"$HEADLESS" roms mslug >"$WORK/dat-mslug.txt" 2>/dev/null
o=$(python3 - "$WORK/dat.dat" "$WORK/dat-list.txt" "$VER" "$WORK/dat-sf2.txt" "$WORK/dat-mslug.txt" <<'PY'
import sys
import xml.etree.ElementTree as ET
root = ET.parse(sys.argv[1]).getroot()
games = {g.get('name'): g for g in root.findall('game')}
# the drivers the shelf lists (two of them are named neogeo: the BIOS set and the cartridge-less system)
drivers = [l.split('\t')[0] for l in open(sys.argv[2]) if l.strip()]
bad = []
if set(games) != set(drivers) or len(drivers) - len(set(drivers)) != 1:
    bad.append('sets %d, drivers %d (%s)' % (len(games), len(drivers), sorted(set(games) ^ set(drivers))[:5]))
for g in games.values():
    for a in ('cloneof', 'romof'):
        if g.get(a) and g.get(a) not in games:
            bad.append('%s %s=%s' % (g.get('name'), a, g.get(a)))
desc = root.find('header/description').text
if 'FBNeo PS5 ' + sys.argv[3] + ' ' not in desc:
    bad.append('header: ' + desc)
# each ROM the driver lists (but the no-dumps) is in the set with its size and CRC
for f in sys.argv[4:]:
    rows = [l.rstrip('\n').split('\t') for l in open(f)]
    want = {(r[1], int(r[2]), r[3]) for r in rows if r[0].isdigit() and int(r[2]) > 0 and int(r[4], 16) & 0x10000000 == 0}
    name = f.rsplit('-', 1)[1][:-4]
    have = {(r.get('name'), int(r.get('size')), r.get('crc')) for r in games[name].findall('rom')}
    if not want or not want <= have:
        bad.append('%s: %s' % (name, sorted(want - have)[:3]))
print('%d sets (%d BIOS), %d drivers%s' % (len(games), sum(g.get('isbios') == 'yes' for g in games.values()), len(drivers),
      ('; ' + '; '.join(bad[:5])) if bad else ''))
PY
)
expect "echo '$o' | grep -qv ';' && [ -n '$o' ]" "the DAT parses as XML: one set per driver the shelf lists, parents and BIOS sets in it, sf2's and mslug's ROMs as the drivers list them ($o)"
fi

# ---------------------------------------------------------------- 2.2 ----------------------------------------------------
if want 40; then
echo "== 40. the MIPS III core of Killer Instinct (make test-mips3): four builds, known answers, random programs alike"
if [ -x build/host/mips3-test-c0i0 ]; then
	while IFS= read -r l; do
		case "$l" in
			*"  ok: "*) ok "${l#*ok: }" ;;
			*"  FAIL: "*) bad "${l#*FAIL: }" ;;
		esac
	done <<EOF
$(sh tests/run_mips3.sh build/host 2>&1)
EOF
else
	echo "  (skipped: make test-mips3 first)"
fi
fi

if want 41; then
echo "== 41. Killer Instinct's hard disk without the game (make test-kinst-hdd): lookup, IDE, the .diff, a failed allocation"
if [ -x build/host/test-kinst-hdd ]; then
	while IFS= read -r l; do
		case "$l" in
			"  ok: "*) ok "${l#  ok: }" ;;
			"  FAIL: "*) bad "${l#  FAIL: }" ;;
		esac
	done <<EOF
$(sh tests/run_kinst_hdd.sh build/host/test-kinst-hdd "$WORK/kinst-hdd" 2>&1)
EOF
else
	echo "  (skipped: make test-kinst-hdd first)"
fi
fi

# Killer Instinct 1 and 2 on the host app: stand-in ROM sets and synthetic hard disk images (tests/make_chd.py), never
# real ones; SHOTS=<dir> saves the screens (22-*.png)
KICHD() { python3 tests/make_chd.py "$1" --cyls 20 --seed "${2:-5}" >/dev/null; } # KI's 13 heads, 47 sectors
waitlong() { for i in $(seq 1 600); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
shot() { [ -n "${SHOTS:-}" ] && [ -f "$1" ] && mkdir -p "$SHOTS" && python3 -c "import sys; from PIL import Image; Image.open(sys.argv[1]).save(sys.argv[2])" "$1" "$SHOTS/$2"; }
diffinfo() { python3 - "$1" <<'PY'
import struct, sys
d = open(sys.argv[1], 'rb').read()
if d[:8] != b'FBNHDIFF':
    print('not a diff'); sys.exit()
v, ss, sc, n = struct.unpack('<IIII', d[8:24])
lbas = [struct.unpack('<I', d[64 + i * (4 + ss):68 + i * (4 + ss)])[0] for i in range(n)]
fills = [d[68 + i * (4 + ss)] for i in range(n)]
print('v%d %d %d entries %d lbas %s fills %s id %s' % (v, ss, sc, n, ','.join(map(str, lbas)), ','.join('%02x' % f for f in fills), d[24:28].hex()))
PY
}
chd8() { python3 -c "import sys; print(open(sys.argv[1],'rb').read()[84:88].hex())" "$1"; }

if want 42; then
echo "== 42. Killer Instinct 1 and 2 (2.2): the CHD in MAME's layout, the shelf, the game's changes in kinst.diff, out of memory"
# (2.7: FinalBurn Neo's titles, "Killer Instinct" and "Killer Instinct 2", the versions picked with the BIOS DIP switch)
mkset kinst
mkset kinst2uk # (2.7: FinalBurn Neo's KI versions are BIOS choices inside kinst.zip; its clone is KI2's upgrade kit)
mkset kinst2
[ -f "$WORK/ki-A.chd" ] || { KICHD "$WORK/ki-A.chd" 5; KICHD "$WORK/ki-B.chd" 6; KICHD "$WORK/ki2.chd" 7; }
# a. the shelf without the CHD: listed, "needs kinst/kinst.chd next to the ROM zip"; Cross: the message, the folder; the
#    CHD copied while the shelf is open; Cross again: the game starts
T=$(newroot t42a)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
( waitlong "$T/root/logs/boot.log" '\[shelf\] kinst: Killer Instinct needs its hard disk image' && mkdir -p "$T/root/roms/kinst" &&
	cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd" ) &
cp_pid=$!
rc=$(MAXFLIPS=1500 FBNEO_HOST_FRAME_LOG=120 run "$T" "0:0;40:$CROSS;42:0;100:$CROSS;102:0;160:$CROSS;162:0;$(QUITAT 450)" "30,70")
wait $cp_pid
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[games\] kinst: hard disk kinst: missing, kinst/kinst.chd expected in $T/root/roms/kinst' $B" "the shelf lists Killer Instinct without its CHD: missing, kinst/kinst.chd expected beside kinst.zip"
expect "grep -qF '[shelf] kinst: Killer Instinct needs its hard disk image: copy MAME'\\''s kinst.chd into $T/root/roms/kinst and press Cross again.' $B" "Cross: \"Hard disk image missing\": the game as the shelf names it, MAME's file name, the whole folder"
expect "grep -q 'hard disk 0 (kinst): $T/root/roms/kinst/kinst.chd\$' $B && grep -q 'running kinst \"Killer Instinct\"' $B" "the CHD copied while the shelf is open: Cross looks again and starts the game"
expect "grep -q 'running kinst \"Killer Instinct\" (MIDWAY), 58.980 fps (at 60 Hz, vsync)' $B" "the board's 58.98 Hz (6.25 MHz / 406 x 261), paced by the 60 Hz vsync"
n=$(grep -c '\[emu\] frame [0-9]*: core' $B)
avg=$(sed -n 's/.*\[emu\] frame [0-9]*: core \([0-9.]*\) ms/\1/p' $B | awk '{s+=$1; if ($1>m) m=$1} END {if (NR) printf "%.1f ms average, %.1f ms at most", s/NR, m}')
expect "[ $n = 120 ]" "the core's time per frame, logged for 120 frames (host, ASan: $avg)"
expect "grep -q 'HDD: warning: .*kinst.chd has SHA-1 .*, the driver names 81d833236e994528d1482979261401b198d1ca53' $B" "a CHD that isn't the driver's (SHA-1): a warning in the log"
nosan "$T"
shot "$T/dump/flip00030.ppm" 22-shelf-ki-missing-chd.png
shot "$T/dump/flip00070.ppm" 22-missing-message-en.png
# the same in German
T=$(newroot t42a-de)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
echo "language=4" >>"$T/root/fbneo-ps5.ini"
rc=$(MAXFLIPS=600 run "$T" "0:0;40:$CROSS;42:0;100:$CROSS;102:0;$(SHELFQUIT_AT 140)" "30,70")
expect "[ $rc = 0 ] && grep -qF '[shelf] kinst: Killer Instinct braucht sein Festplatten-Image: kopiere MAMEs kinst.chd nach $T/root/roms/kinst und drücke noch einmal Kreuz.' $T/root/logs/boot.log" "the message in German"
nosan "$T"
shot "$T/dump/flip00030.ppm" 22-shelf-ki-missing-chd-de.png
shot "$T/dump/flip00070.ppm" 22-missing-message-de.png
# from the command line without its CHD; with a path too long
T=$(newroot t42a-cl)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
rc=$(MAXFLIPS=300 run "$T" "0:0" "" "$T/root/roms/kinst.zip")
expect "grep -qF 'could not start kinst.zip: Hard disk image missing: Killer Instinct needs MAME'\\''s kinst.chd in $T/root/roms/kinst.' $T/root/logs/boot.log && ! grep -q 'running kinst' $T/root/logs/boot.log" "started without its CHD: refused, the game's name, MAME's file name, the folder"
# an image found that FBNeo can't use (not a hard disk CHD): its own message, not "the ROMs may be from another version"
mkdir -p "$T/root/roms/kinst" && { printf 'MComprHD'; head -c 4096 /dev/zero; } >"$T/root/roms/kinst/kinst.chd"
rc=$(MAXFLIPS=300 run "$T" "0:0" "" "$T/root/roms/kinst.zip")
expect "grep -qF 'could not start kinst.zip: The hard disk image can'\\''t be used (not a hard disk CHD, or damaged): $T/root/roms/kinst/kinst.chd.' $T/root/logs/boot.log && ! grep -q 'another version of the set' $T/root/logs/boot.log" "a kinst.chd that isn't a hard disk CHD: \"can't be used\", with its path"
rm -rf "$T/root/roms/kinst"
D=$T/root/$(printf 'd%.0s' $(seq 1 60))/$(printf 'e%.0s' $(seq 1 60))/$(printf 'f%.0s' $(seq 1 60))/$(printf 'g%.0s' $(seq 1 60))
mkdir -p "$D/kinst" && cp "$SETS/kinst/kinst.zip" "$D/" && cp "$WORK/ki-A.chd" "$D/kinst/kinst.chd"
rc=$(MAXFLIPS=300 run "$T" "0:0" "" "$D/kinst.zip")
expect "grep -q 'hard disk 0 (kinst): its path is too long' $T/root/logs/boot.log && grep -q 'The hard disk image.s path is too long (more than 259 characters)' $T/root/logs/boot.log" "a CHD path over 259 characters: its own message"
nosan "$T"
# b. the shelf with the CHD (no note), a state saved and loaded from the pause menu: the CHD never written
T=$(newroot t42b)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst" && cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
sum=$(sha256sum <"$T/root/roms/kinst/kinst.chd")
rc=$(MAXFLIPS=1500 run "$T" "0:0;40:$CROSS;42:0;200:$L3R3;202:0;210:$DOWN;212:0;220:$CROSS;222:0;230:$CIRCLE;232:0;260:$L3R3;262:0;270:$DOWN;272:0;278:$DOWN;280:0;286:$CROSS;288:0;$(QUITAT 330)" "30")
expect "[ $rc = 0 ] && grep -q '\[games\] kinst: hard disk kinst: $T/root/roms/kinst/kinst.chd\$' $T/root/logs/boot.log" "the shelf finds the CHD (no note)"
expect "grep -q 'save state 1: ok' $T/root/logs/boot.log && grep -q 'load state 1: ok' $T/root/logs/boot.log" "save and load a state from the pause menu"
expect "[ \"\$(sha256sum <$T/root/roms/kinst/kinst.chd)\" = \"$sum\" ]" "the CHD's sha256 unchanged"
nosan "$T"
shot "$T/dump/flip00030.ppm" 22-shelf-ki-ready.png
# c. on a share: the shelf's hint, a clone (kinst2uk) with its parent's CHD on the share
T=$(newroot t42c)
mkdir -p "$T/share/kinst2"
cp "$SETS/kinst2uk/"*.zip "$T/share/"
cp "$WORK/ki2.chd" "$T/share/kinst2/kinst2.chd"
echo "smb://10.0.0.5/games" >"$T/root/shares.txt"
before=$(find "$T/share" -type f -exec sha256sum {} + | sort)
rc=$(FBNEO_HOST_REALTIME=1 MAXFLIPS=1500 FBNEO_HOST_NETFS_DIR="$T/share" run "$T" "0:0;300:$RIGHT;302:0;330:$CROSS;332:0;$(QUITAT 600)" "290,320")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[games\] kinst2uk: hard disk kinst2: /smb/10.0.0.5/games/kinst2/kinst2.chd (on a network share)' $B" "kinst2uk on a share: its parent's kinst2/kinst2.chd on the share, said to be there"
expect "grep -q 'loading /smb/10.0.0.5/games/kinst2uk.zip' $B && grep -q 'hard disk 0 (kinst2): /smb/10.0.0.5/games/kinst2/kinst2.chd (on a network share)' $B && grep -q 'running kinst2uk' $B" "the clone starts with the parent's CHD from the share"
expect "[ \"\$(find $T/share -type f -exec sha256sum {} + | sort)\" = \"$before\" ]" "nothing written to the share (the .diff stays on the console)"
expect "[ \"\$(awk '/\[games\] kinst2uk: hard disk/ {g=NR} /\[shelf\] tab/ {t=NR} /loading .*kinst2uk.zip/ {print (g < t) ? \"kept\" : \"again\"; exit}' $B)\" = kept ]" "Cross on a set whose CHD the scan found: not looked for again on the shelf (no share access on the UI thread)"
nosan "$T"
shot "$T/dump/flip00290.ppm" 22-share-hint.png
# d. an unreadable part of the CHD (cut short while the game runs): counted, said once
T=$(newroot t42d)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst" && cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
( waitlong "$T/root/logs/boot.log" 'running kinst' && truncate -s 200000 "$T/root/roms/kinst/kinst.chd" ) &
cp_pid=$!
rc=$(FBNEO_HOST_HDD_READS="120:6000:4;180:7000:4" MAXFLIPS=600 run "$T" "0:0;$(QUITAT 260)" "" "$T/root/roms/kinst.zip")
wait $cp_pid
expect "[ $(grep -c 'hard disk: [0-9]* sector(s) of the image could not be read' $T/root/logs/boot.log) = 1 ] && [ $(grep -c '\[notify\] .*parts of the hard disk image could not be read' $T/root/logs/boot.log) = 1 ]" "sectors that can't be read: logged and said once (a notification)"
nosan "$T"
# e. KI2: kinst2/kinst2.chd
T=$(newroot t42e)
cp "$SETS/kinst2/kinst2.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst2" && cp "$WORK/ki2.chd" "$T/root/roms/kinst2/kinst2.chd"
rc=$(MAXFLIPS=400 run "$T" "0:0;$(QUITAT 150)" "" "$T/root/roms/kinst2.zip")
expect "[ $rc = 0 ] && grep -q 'hard disk 0 (kinst2): $T/root/roms/kinst2/kinst2.chd' $T/root/logs/boot.log && grep -q 'running kinst2 \"Killer Instinct 2\"' $T/root/logs/boot.log" "Killer Instinct 2 starts with kinst2/kinst2.chd"
nosan "$T"
# f. the game's changes end to end (a host hook stands for the game's IDE writes): the periodic save on a thread of its
#    own while the game runs on (the write held 1.5 s); then (no periodic save) the pause menu, a save state and the end
#    each write what came before them
T=$(newroot t42f)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst" && cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
sum=$(sha256sum <"$T/root/roms/kinst/kinst.chd")
rc=$(FBNEO_HOST_HDD_WRITES="20:100:2:161" FBNEO_HOST_HDD_WRITE_DELAY_MS=1500 MAXFLIPS=2000 run "$T" "0:0;$(QUITAT 400)" "" "$T/root/roms/kinst.zip")
B=$T/root/logs/boot.log
s=$(sed -n 's/.*hard disk: periodic save of [0-9]* bytes started (frame \([0-9]*\)).*/\1/p' $B | head -1)
e=$(sed -n 's/.*hard disk: periodic save done (frames [0-9]*-\([0-9]*\)).*/\1/p' $B | head -1)
expect "[ $rc = 0 ] && [ -n \"$s\" ] && [ -n \"$e\" ] && [ \$(( ${e:-0} - ${s:-0} )) -ge 10 ]" "the periodic save: on its own thread, the game ran on meanwhile (frames ${s:-?}-${e:-?}, the write held 1.5 s)"
expect "diffinfo $T/root/saves/kinst.diff | grep -q 'entries 2 lbas 100,101 '" "... kinst.diff written by it"
rc=$(FBNEO_HOST_HDD_PERIOD_S=1000 FBNEO_HOST_HDD_WRITES="100:300:1:162;140:350:1:164;200:400:1:163" FBNEO_HOST_QUIT_AFTER=14 MAXFLIPS=2000 \
	run "$T" "0:0;120:$L3R3;122:0;130:$CIRCLE;132:0;170:$L3R3;172:0;180:$DOWN;182:0;190:$CROSS;192:0;200:$CIRCLE;202:0" "" "$T/root/roms/kinst.zip")
expect "[ $rc = 0 ] && [ \$(grep -c 'hard disk: changes written at the pause menu: ok' $B) = 2 ] && grep -q 'save state 1: ok' $B && grep -q \"hard disk: changes written at the game's end: ok\" $B" "the pause menu (each time it opens: the save state's menu too) and the end write the changes at once"
o=$(diffinfo "$T/root/saves/kinst.diff")
expect "echo '$o' | grep -q '^v2 512 12220 entries 5 lbas 100,101,300,350,400 fills a1,a1,a2,a4,a3 id $(chd8 "$WORK/ki-A.chd")\$'" "kinst.diff: v2, every sector written, the CHD's id ($o)"
expect "[ \"\$(sha256sum <$T/root/roms/kinst/kinst.chd)\" = \"$sum\" ] && [ ! -e $T/root/saves/kinst.diff.tmp ]" "the CHD unchanged, no .tmp left"
nosan "$T"
# i. A -> B -> A: another CHD sets kinst.diff aside, the first one's comes back
cp "$WORK/ki-B.chd" "$T/root/roms/kinst/kinst.chd"
rc=$(FBNEO_HOST_HDD_WRITES="20:500:1:177" MAXFLIPS=600 run "$T" "0:0;$(QUITAT 120)" "" "$T/root/roms/kinst.zip")
a8=$(chd8 "$WORK/ki-A.chd"); b8=$(chd8 "$WORK/ki-B.chd")
expect "[ -f $T/root/saves/kinst.diff.$a8 ] && grep -q 'kinst.diff was made for another hard disk image: kept as kinst.diff.$a8' $T/root/logs/boot.log && diffinfo $T/root/saves/kinst.diff | grep -q 'lbas 500 .* id $b8'" "another CHD: kinst.diff set aside as kinst.diff.$a8 (said), the new one's own kinst.diff"
cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
rc=$(MAXFLIPS=600 run "$T" "0:0;$(QUITAT 120)" "" "$T/root/roms/kinst.zip")
expect "[ -f $T/root/saves/kinst.diff.$b8 ] && [ ! -e $T/root/saves/kinst.diff.$a8 ] && grep -q 'saved changes were put back (kinst.diff.$a8)' $T/root/logs/boot.log && grep -q 'kinst.diff was made for another hard disk image: kept as kinst.diff.$b8' $T/root/logs/boot.log && diffinfo $T/root/saves/kinst.diff | grep -q 'lbas 100,101,300,350,400 .* id $a8'" "the first CHD again: its changes put back, the other's set aside as kinst.diff.$b8"
# j. the next start: nothing to say (the notices were that start's)
rc=$(MAXFLIPS=600 run "$T" "0:0;$(QUITAT 120)" "" "$T/root/roms/kinst.zip")
expect "[ $rc = 0 ] && ! grep -q '\[notify\]' $T/root/logs/boot.log && grep -q 'hard disk kinst: .*kinst.chd, not the SHA-1' $T/root/logs/boot.log" "the next start: no notice of the earlier ones"
nosan "$T"
# k. no thread for the periodic save: the changes are written at the pause menu and at the end
T=$(newroot t42k)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst" && cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
rc=$(FBNEO_HOST_NO_THREADS=1 FBNEO_HOST_HDD_WRITES="20:10:1:17;400:11:1:18" MAXFLIPS=1500 run "$T" "0:0;380:$L3R3;382:0;390:$CIRCLE;392:0;$(QUITAT 440)" "" "$T/root/roms/kinst.zip")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q 'no thread for the periodic save (the system refused it)' $B && [ \$(grep -c 'changes written at the pause menu: ok' $B) = 2 ]" "no thread: written each time the pause menu opens (the last time to quit), the game unharmed"
expect "diffinfo $T/root/saves/kinst.diff | grep -q 'entries 2 lbas 10,11 '" "... both writes in kinst.diff"
nosan "$T"
# l. std::bad_alloc while the changes are taken, then in the writer: kept, written later, one notice
T=$(newroot t42l)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst" && cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
rc=$(FBNEO_HOST_HDD_OOM=take FBNEO_HOST_HDD_WRITES="20:10:1:17" MAXFLIPS=1500 run "$T" "0:0;380:$L3R3;382:0;390:$CIRCLE;392:0;$(QUITAT 440)" "" "$T/root/roms/kinst.zip")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q 'out of memory taking the changes: kept, written later' $B && grep -q 'changes written at the pause menu: ok' $B && diffinfo $T/root/saves/kinst.diff | grep -q 'lbas 10 '" "out of memory taking the changes: kept, written at the pause menu"
rm -f "$T/root/saves/kinst.diff"
rc=$(FBNEO_HOST_HDD_OOM=write FBNEO_HOST_HDD_WRITES="20:12:1:19;300:13:1:20" MAXFLIPS=1500 run "$T" "0:0;$(QUITAT 480)" "" "$T/root/roms/kinst.zip")
expect "[ $rc = 0 ] && grep -q 'out of memory in the writer: the changes are kept, written later' $B && [ \$(grep -c '\[notify\] .*changes could not be saved' $B) = 1 ] && diffinfo $T/root/saves/kinst.diff | grep -q 'lbas 12,13 '" "out of memory in the writer: kept, one notice, written at the end"
nosan "$T"
# m. out of memory while Killer Instinct starts: the message, nothing left open, the shelf goes on
T=$(newroot t42m)
cp "$SETS/kinst/kinst.zip" "$T/root/roms/"
mkdir -p "$T/root/roms/kinst" && cp "$WORK/ki-A.chd" "$T/root/roms/kinst/kinst.chd"
rc=$(FBNEO_HOST_OOM_START=disk MAXFLIPS=800 run "$T" "0:0;40:$CROSS;42:0;100:$CROSS;102:0;$(SHELFQUIT_AT 160)" "70")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[burn\] kinst: out of memory while it started' $B && grep -q 'could not start kinst.zip: Not enough memory to start the game.' $B" "out of memory as it starts: \"Not enough memory to start the game.\""
expect "grep -q 'OPTIONS\|leaving' $B && ! grep -q 'running kinst' $B" "... back to the shelf, quit from there"
nosan "$T"
shot "$T/dump/flip00070.ppm" 22-oom-start.png
fi

if want 43; then
echo "== 43. the Midway boards after upstream's MIPS III, DCS2K and ADSP-2100 changes: 15 sets start and replay a state under ASan"
# stand-in ROMs (the CPUs run whatever the pattern decodes to: the pictures are blank), Killer Instinct 1 and 2 with
# synthetic CHDs in MAME's layout beside them
[ -f "$WORK/ki-A.chd" ] || { KICHD "$WORK/ki-A.chd" 5; KICHD "$WORK/ki2.chd" 7; }
for g in kinst kinst2 mk mk2 nbajam nbajamte smashtv trog narc totcarn mk3 umk3 wwfmania openice revx; do
	mkset $g
	case $g in
		kinst) mkdir -p "$SETS/kinst/kinst" && cp "$WORK/ki-A.chd" "$SETS/kinst/kinst/kinst.chd" ;;
		kinst2) mkdir -p "$SETS/kinst2/kinst2" && cp "$WORK/ki2.chd" "$SETS/kinst2/kinst2/kinst2.chd" ;;
	esac
	o=$("$HEADLESS" run "$SETS/$g" $g 120 --state 2>"$WORK/h43-$g.err"); rc=$?
	expect "[ $rc = 0 ] && echo '$o' | grep -q 'state replay same' && ! grep -q 'AddressSanitizer\|runtime error' $WORK/h43-$g.err" "$g: $(echo "$o" | head -1 | cut -c1-70)"
done
o=$("$HEADLESS" list 2>/dev/null | awk -F'\t' '$1=="revx" || $1=="revx1" || $1=="revxp5" {print $1 "=" $2}' | sort | tr '\n' ' ')
expect "echo '$o' | grep -q 'revx1=revx ' && echo '$o' | grep -q 'revxp5=revx ' && echo '$o' | grep -q 'revx= '" "Revolution X: revx is the parent now, revx1 and revxp5 its clones ($o)"
fi

if want 44; then
echo "== 44. from Snes9x PS5 2.11: the eboot's imports and C++ runtime, the version stamp, std::bad_alloc, threads, the crash report, the helper's HTTP limits, ShadowMount+'s folder"
SDKLIB=${PS5_PAYLOAD_SDK:-/opt/ps5-payload-sdk}/target/lib
stop44() { pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; pkill -f 'http.server 1[89][0-9][0-9][0-9]' 2>/dev/null; sleep 0.3; }
waitfor44() { for i in $(seq 1 100); do grep -q "$2" "$1" 2>/dev/null && return 0; sleep 0.1; done; return 1; }
CVER=$(sed -n 's/.*"contentVersion": "\([0-9.]*\)".*/\1/p' app/sce_sys/param.json)
# a. the PIE of the last build: the original modules plus optional GPU graphics modules, its own C++ runtime
if [ -f build/app/fbneo-pie.elf ] && [ -d "$SDKLIB" ]; then
	python3 tools/check_imports.py build/app/fbneo-pie.elf "$SDKLIB" --gpu >"$WORK/imports.txt" 2>&1
	rc=$?
	expect "[ $rc = 0 ] && grep -q '^check_imports: ok' $WORK/imports.txt && ! grep -q 'libkernel_sys\|libkernel_web' $WORK/imports.txt" "the app's PIE: only supported modules, every import resolved, no C++ runtime import"
	if command -v llvm-dwarfdump-18 >/dev/null && command -v llvm-readelf-18 >/dev/null; then
		P=build/app/fbneo-pie.elf
		pers=$(llvm-readelf-18 -sW $P | awk '$NF=="__gxx_personality_v0" && $2 != "0000000000000000" {print $2}' | sed 's/^0*//' | head -1)
		slots=$(llvm-dwarfdump-18 --eh-frame $P 2>/dev/null | awk '/Personality Address/ {print $3}' | sed 's/^0*//' | sort -u)
		ok44=1
		[ -n "$pers" ] && [ -n "$slots" ] || ok44=0
		for s in $slots; do llvm-readelf-18 -rW $P | grep -qi "^0*$s .*R_X86_64_RELATIVE *0*$pers\$" || ok44=0; done
		expect "[ $ok44 = 1 ]" "the eboot's exceptions: its own __gxx_personality_v0 (0x$pers), every CIE's personality slot ($(echo $slots | tr ' ' ,)) relocated to it"
		expect "llvm-readelf-18 -sW $P | awk '\$NF==\"_Znwm\" && \$5==\"LOCAL\"' | grep -q . && llvm-readelf-18 -sW $P | awk '\$NF==\"__cxa_throw\" && \$5==\"LOCAL\"' | grep -q ." "operator new and __cxa_throw are the eboot's own"
	fi
else
	echo "  (skipped: build/app/fbneo-pie.elf or the SDK isn't there -- make ps5 first)"
fi
if [ -d "$SDKLIB" ] && command -v ld.lld >/dev/null && command -v clang >/dev/null; then
	mkdir -p "$WORK/imp"
	printf 'int statfs(const char*, void*);\nint _start(void) { return statfs("/", 0); }\n' >"$WORK/imp/bad.c"
	clang -fPIC -c -o "$WORK/imp/bad.o" "$WORK/imp/bad.c" &&
		ld.lld -pie --no-dynamic-linker -e _start -o "$WORK/imp/bad.elf" "$WORK/imp/bad.o" --as-needed "$SDKLIB/libkernel.so" "$SDKLIB/libkernel_sys.so"
	python3 tools/check_imports.py "$WORK/imp/bad.elf" "$SDKLIB" >"$WORK/imp/out.txt" 2>&1
	rc=$?
	expect "[ $rc = 1 ] && grep -q 'NEEDED libkernel_sys.sprx: not a module the app may load' $WORK/imp/out.txt && grep -q 'import statfs: not in an allowed module (only in libkernel_sys.so)' $WORK/imp/out.txt" "a PIE importing statfs: refused, naming libkernel_sys"
	python3 tools/check_imports.py "$WORK/imp/bad.elf" "$SDKLIB" --gpu >"$WORK/imp/out-gpu.txt" 2>&1
	rc=$?
	expect "[ $rc = 1 ] && grep -q 'NEEDED libkernel_sys.sprx: not a module the app may load' $WORK/imp/out-gpu.txt" "GPU graphics modules do not admit libkernel_sys"
	printf 'extern char sceAgcInit;\nvoid* p = &sceAgcInit;\nint _start(void) { return p != 0; }\n' >"$WORK/imp/gpu.c"
	clang -fPIC -c -o "$WORK/imp/gpu.o" "$WORK/imp/gpu.c" &&
		ld.lld -pie --no-dynamic-linker -e _start -o "$WORK/imp/gpu.elf" "$WORK/imp/gpu.o" --as-needed "$SDKLIB/libSceAgc.so"
	python3 tools/check_imports.py "$WORK/imp/gpu.elf" "$SDKLIB" >"$WORK/imp/gpu-default.txt" 2>&1
	rc=$?
	expect "[ $rc = 1 ] && grep -q 'NEEDED libSceAgc.sprx: not a module the app may load' $WORK/imp/gpu-default.txt" "graphics modules require the explicit GPU check mode"
	python3 tools/check_imports.py "$WORK/imp/gpu.elf" "$SDKLIB" --gpu >"$WORK/imp/gpu-enabled.txt" 2>&1
	rc=$?
	expect "[ $rc = 0 ] && grep -q '^check_imports: ok' $WORK/imp/gpu-enabled.txt" "GPU check mode resolves the graphics import against its SDK stub"
	for sym in __gxx_personality_v0 __dynamic_cast __cxa_get_globals; do
		printf 'extern char %s;\nvoid* p = &%s;\nint _start(void) { return p != 0; }\n' $sym $sym >"$WORK/imp/$sym.c"
		clang -fPIC -c -o "$WORK/imp/$sym.o" "$WORK/imp/$sym.c" &&
			ld.lld -pie --no-dynamic-linker -e _start -o "$WORK/imp/$sym.elf" "$WORK/imp/$sym.o" --as-needed "$SDKLIB/libkernel.so" "$SDKLIB/libSceLibcInternal.so"
		python3 tools/check_imports.py "$WORK/imp/$sym.elf" "$SDKLIB" >"$WORK/imp/$sym.txt" 2>&1
		rc=$?
		expect "[ $rc = 1 ] && grep -q 'import $sym: the C++ runtime .* must be the eboot.s own' $WORK/imp/$sym.txt" "a PIE importing $sym from the system: refused"
	done
	make -s --eval 'print-app-stubs: ; @echo $(APP_STUBS)' print-app-stubs >"$WORK/imp/stubs.txt" 2>&1
	expect "grep -q '/libkernel.so' $WORK/imp/stubs.txt && ! grep -q 'libkernel_sys\|libkernel_web' $WORK/imp/stubs.txt" "the app's link takes no libkernel_sys / libkernel_web stub"
	expect "make -n -p build/app/fbneo-pie.elf 2>/dev/null | grep -A2 '^build/app/fbneo-pie.elf:' | grep -q check_imports.py" "make ps5 runs the check on every link of the PIE"
	# (2.2's final review) no function of the SDK's libc.a(syscalls.o) -- raw system calls -- in the app: a call to link()
	# (only libkernel_sys exports it) is taken from there; dup, which libkernel.so's stub has too, is not
	python3 tools/check_syscalls.py rsp "$SDKLIB/libc.a" "$WORK/imp/sys.rsp"
	for prog in link dup; do
		if [ $prog = link ]; then
			printf 'int link(const char*, const char*);\nint _start(void) { return link("a", "b"); }\n' >"$WORK/imp/sc-$prog.c"
		else
			printf 'int dup(int);\nint _start(void) { return dup(0); }\n' >"$WORK/imp/sc-$prog.c"
		fi
		clang -fPIC -c -o "$WORK/imp/sc-$prog.o" "$WORK/imp/sc-$prog.c" &&
			ld.lld -pie --no-dynamic-linker -e _start -o "$WORK/imp/sc-$prog.elf" "$WORK/imp/sc-$prog.o" --as-needed "$SDKLIB/libkernel.so" \
				"$SDKLIB/libc.a" @"$WORK/imp/sys.rsp" >"$WORK/imp/sc-$prog.trace" 2>&1
		python3 tools/check_syscalls.py check "$WORK/imp/sc-$prog.trace" >"$WORK/imp/sc-$prog.txt" 2>&1
		eval "rc_$prog=\$?"
	done
	expect "[ $rc_link = 1 ] && grep -q 'sc-link.o calls link: a raw system call from libc.a(syscalls.o)' $WORK/imp/sc-link.txt" "a PIE calling link(): refused (taken from libc.a(syscalls.o), a raw system call)"
	expect "[ $rc_dup = 0 ] && grep -q '^check_syscalls: ok' $WORK/imp/sc-dup.txt" "... dup(), which libkernel's stub has: allowed"
	if [ -f build/app/fbneo-pie.trace ]; then
		python3 tools/check_syscalls.py check build/app/fbneo-pie.trace >"$WORK/imp/pie-sys.txt" 2>&1
		expect "[ $? = 0 ] && grep -q '^check_syscalls: ok' $WORK/imp/pie-sys.txt" "the app's PIE of the last make ps5: no function of libc.a(syscalls.o)"
	fi
	expect "make -n -p build/app/fbneo-pie.elf 2>/dev/null | grep -A4 '^build/app/fbneo-pie.elf:' | grep -q check_syscalls.py" "make ps5 runs that check on every link of the PIE"
else
	echo "  (skipped: no SDK, ld.lld or clang for the check's own test)"
fi
# b. a new VERSION rebuilds what is built with it, not the core; the same one nothing; an asset rebuilds its object
expected_stamp=$(cat build/defs.stamp 2>/dev/null)
cp -p build/defs.stamp "$WORK/defs.stamp.keep" 2>/dev/null
make -n build/host/fbneo-ps5-host build/host/fbneo-ps5-installer VERSION=9.8.7 >"$WORK/t44-make-new.txt" 2>&1
[ -f "$WORK/defs.stamp.keep" ] && cp -p "$WORK/defs.stamp.keep" build/defs.stamp
make -n build/host/fbneo-ps5-host build/host/fbneo-ps5-installer >"$WORK/t44-make-same.txt" 2>&1
[ -f "$WORK/defs.stamp.keep" ] && cp -p "$WORK/defs.stamp.keep" build/defs.stamp
expect "grep -q 'main-boot.cpp' $WORK/t44-make-new.txt && grep -q 'installer_main.cpp' $WORK/t44-make-new.txt && grep -q 'fe_shelf.cpp' $WORK/t44-make-new.txt && grep -q 'fe_burn.cpp' $WORK/t44-make-new.txt && ! grep -q 'd_cps1.cpp\|mips3.cpp' $WORK/t44-make-new.txt" "a new VERSION: the objects that carry it are built again, not the core (make -n)"
expect "! grep -q 'main-boot.cpp\|installer_main.cpp' $WORK/t44-make-same.txt" "... the same VERSION: nothing built again"
# Model deletion as a prerequisite so make -j cannot recreate the stamp before removing it.
make -s --eval 'audit-rm-stamp: ; @rm -f build/defs.stamp' --eval 'build/defs.stamp: audit-rm-stamp' build/defs.stamp >"$WORK/t44-make-clean.txt" 2>&1
rc=$?
stamp=$(cat build/defs.stamp 2>/dev/null)
[ -f "$WORK/defs.stamp.keep" ] && cp -p "$WORK/defs.stamp.keep" build/defs.stamp
expect "[ $rc = 0 ] && [ -n \"$expected_stamp\" ] && [ \"$stamp\" = \"$expected_stamp\" ]" "the stamp removed during the run (make clean <target>): made again with the build identity (exit $rc)"
deps_ok=1
for pair in frontend/data/cacert.pem:fe_tlshttp frontend/assets/fonts/Roboto-Regular.ttf:fe_text ../src/dep/libs/lib7z/7z.h:fe_7z; do
	make -n -W "${pair%%:*}" "build/host/port/frontend/${pair##*:}.o" 2>&1 | grep -q "frontend/${pair##*:}.cpp" || { deps_ok=0; echo "    not rebuilt: ${pair##*:}.o for ${pair%%:*}"; }
done
expect "[ $deps_ok = 1 ]" "a changed CA list, font or 7z header rebuilds the object it is built into"
# c. the eboot's operator new: a failed allocation is std::bad_alloc
mkdir -p "$WORK/t44-new"
cat >"$WORK/t44-new/main.cpp" <<'EOF'
#include <cstdint>
#include <cstdio>
#include <new>
int main()
{
	int caught = 0;
	volatile size_t huge = SIZE_MAX / 2 + 1;
	try { void* p = ::operator new(huge); ::operator delete(p); } catch (const std::bad_alloc&) { caught++; }
	try { char* p = new char[huge]; delete[] p; } catch (const std::bad_alloc&) { caught++; }
	try { void* p = ::operator new(huge, std::align_val_t(64)); ::operator delete(p, std::align_val_t(64)); } catch (const std::bad_alloc&) { caught++; }
	void* q = ::operator new(huge, std::nothrow);
	void* r = ::operator new(16);
	::operator delete(r);
	std::printf("caught %d, nothrow %s\n", caught, q ? "allocated" : "null");
	return caught == 3 && !q ? 0 : 1;
}
EOF
g++ -std=c++20 -O1 -fno-rtti -o "$WORK/t44-new/rt" "$WORK/t44-new/main.cpp" proto/native/tooling/native/app_cpp_runtime.cpp -Wno-alloc-size-larger-than >"$WORK/t44-new/build.txt" 2>&1
"$WORK/t44-new/rt" >"$WORK/t44-new/out.txt" 2>&1
rc=$?
expect "[ $rc = 0 ] && grep -q 'caught 3, nothrow null' $WORK/t44-new/out.txt" "the eboot's operator new: a failed allocation throws std::bad_alloc (new, new[], aligned), nothrow gives null (got $rc: $(head -c 80 $WORK/t44-new/out.txt))"
# d. the start-up self-test (debug logs on)
T=$(newroot t44-exc)
rc=$(run "$T" "0:0;30:$OPTIONS;32:0;40:$CROSS;42:0" "")
expect "grep -q \"\[boot\] exceptions: ok (our throw caught, libc++'s std::invalid_argument caught, operator new's std::bad_alloc not tried on the host)\" $T/root/logs/boot.log" "the start-up self-test: exceptions: ok"
# e. the helper's HTTP client: a chunk size near 2^64 is over the limit at once
stop44
T=$(newroot t44-chunk)
mkdir -p "$T/root/covers/FBNeo"
OPORT=$((18000 + RANDOM % 1900))
python3 tests/odd_http_server.py $OPORT bigchunk 2>"$T/server.txt" &
osp=$!
sleep 0.5
printf 'FBNeo/Big.png\thttp://127.0.0.1:%s/big.png\n' $OPORT >"$T/root/covers/wanted.txt"
FBNEO_PS5_ROOT=$T/root ASAN_OPTIONS=detect_leaks=0 timeout 8 "$HELPER" >"$T/helper.txt" 2>&1
kill $osp 2>/dev/null; wait $osp 2>/dev/null
stop44
H="$T/root/logs/helper.log"
expect "grep -q 'GET http://127.0.0.1:$OPORT/big.png -> -2,' $H && ! grep -q 'a chunk stopped' $H" "a chunk bigger than the answer may be: refused at once as too big (-2), not read on"
expect "[ \$(grep -c 'GET /big.png' $T/server.txt) = 1 ]" "... asked once"
# f. a redirect from HTTPS down to plain HTTP isn't followed
C=$WORK/t44-certs; rm -rf "$C"; mkdir -p "$C"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$C/ca.key" -out "$C/ca.pem" -days 30 -subj "/CN=FBNeo PS5 Test CA" 2>/dev/null
openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout "$C/srv.key" -out "$C/srv.csr" -subj "/CN=localhost" 2>/dev/null
printf 'subjectAltName=DNS:localhost\nbasicConstraints=CA:FALSE\n' >"$C/ext.cnf"
openssl x509 -req -in "$C/srv.csr" -CA "$C/ca.pem" -CAkey "$C/ca.key" -CAcreateserial -out "$C/srv.pem" -days 30 -extfile "$C/ext.cnf" 2>/dev/null
T=$(newroot t44-down)
mkdir -p "$T/root/covers/FBNeo"
HPORT=$((18000 + RANDOM % 1900))
python3 tests/odd_http_server.py $HPORT bigchunk 2>"$T/plain.txt" &
p1=$!
python3 tests/odd_http_server.py $((HPORT + 1)) downgrade "$C/srv.pem" "$C/srv.key" "http://127.0.0.1:$HPORT/big.png" 2>"$T/tls.txt" &
p2=$!
sleep 0.6
printf 'FBNeo/Down.png\thttps://localhost:%s/down.png\n' $((HPORT + 1)) >"$T/root/covers/wanted.txt"
FBNEO_EXTRA_CA=$C/ca.pem FBNEO_PS5_ROOT=$T/root ASAN_OPTIONS=detect_leaks=0 timeout 6 "$HELPER" >"$T/helper.txt" 2>&1
kill $p1 $p2 2>/dev/null; wait $p1 $p2 2>/dev/null
stop44
H="$T/root/logs/helper.log"
expect "grep -q 'GET /down.png' $T/tls.txt && grep -q 'from HTTPS to plain HTTP: not followed' $H && ! grep -q 'GET' $T/plain.txt" "a redirect from https:// to http://: not followed, the plain server never asked"
expect "! grep -q 'runtime error\|AddressSanitizer' $T/helper.txt" "no sanitizer reports"
# g. no thread at all (the system refuses every one): the shelf draws, a game starts, there is no sound, notices still come
T=$(newroot t44-nothreads)
addset pacman "$T/root/roms"
rc=$(FBNEO_HOST_NO_THREADS=1 MAXFLIPS=600 run "$T" "0:0;60:$CROSS;62:0;$(QUITAT 200)" "")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q 'loading .*pacman.zip' $B && grep -q 'running pacman' $B" "no threads at all: the shelf works and the game starts (exit $rc)"
expect "grep -q 'no thread for the sound' $B && grep -q '\[covers\] no thread for the covers' $B" "... no sound (said), no covers (said): the app does not end"
nosan "$T"
# h. the crash report with rbp holding no frame (-O3 code): the stack scan first, the report whole
T=$(newroot t44-crash)
FBNEO_HOST_CRASH_HANDLER=1 FBNEO_HOST_CRASH_TEST=1 FBNEO_PS5_ROOT=$T/root FBNEO_PS5_HOMEBREW=$T/homebrew \
	ASAN_OPTIONS=detect_leaks=0:handle_segv=0:allow_user_segv_handler=1 timeout 30 "$BIN" >"$T/out.txt" 2>&1
rc=$?
B=$T/root/logs/boot.log
expect "[ $rc = 1 ] && grep -q '== CRASH ==' $B && grep -q 'signal 11 (SIGSEGV)' $B && grep -q 'stage\[boot\] = crash test' $B && grep -q '== END CRASH ==' $B" "a fault with a garbage rbp: the crash report is written whole (exit $rc)"
expect "grep -q 'SIGSYS' coreorbis/orbis-shims/ProsperoCrash.cpp && grep -q 'SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT, SIGTRAP, SIGSYS' coreorbis/orbis-shims/ProsperoCrash.cpp" "SIGSYS (a call the console refuses a title) is caught and named too"
# i. ShadowMount+: the payload and the helper's updates go to the folder the console runs the app from, never a second
#    copy in /data/homebrew; an image is said, not written; a place that can't be told for sure: /data/homebrew, as 2.1
stop44
T=$(newroot t44-place)
M=$T; [ ${#T} -le 56 ] || M=$(mktemp -d /tmp/fbn44.XXXXXX)
SX=$M/sysex; U=$M/usb0/homebrew/PPSA99924
FBNEO_PS5_ROOT=$T/root FBNEO_PS5_HOMEBREW=$T/homebrew FBNEO_PS5_APPMETA=$T/appmeta ASAN_OPTIONS=detect_leaks=0 timeout 60 "$INSTALLER" >"$T/inst0.txt" 2>&1 &
waitfor44 $T/root/logs/installer.log 'listening on 127.0.0.1'
stop44
rm -rf "${SX:?}" "${M:?}/usb0" && mkdir -p $SX/app $M/usb0/homebrew && cp -r $T/homebrew/PPSA99924 $U
sums44() { ( cd $1 && find . -type f | sort | xargs sha256sum ); }
ver44() { sed -i "s/\"contentVersion\": \"[0-9.]*\"/\"contentVersion\": \"$2\"/" $1/sce_sys/param.json; }
ln -s $U $SX/app/PPSA99924
MNT="$SX/app/PPSA99924|nullfs|$U|rw;$M/usb0|exfatfs|/dev/da0s1|rw"
echo "eboot usb old" >$U/eboot.bin; ver44 $U 00.900.000
env FBNEO_SYSTEM_EX=$SX FBNEO_SHADOWMNT=$M/shadowmnt FBNEO_USER_APP=$M/userapp FBNEO_PS5_ROOT=$T/root FBNEO_PS5_HOMEBREW=$M/hb2 \
	FBNEO_PS5_APPMETA=$T/appmeta FBNEO_HOST_MOUNTS="$MNT" ASAN_OPTIONS=detect_leaks=0 timeout 60 "$INSTALLER" >"$T/inst1.txt" 2>&1 &
waitfor44 $T/inst1.txt 'listening on 127.0.0.1'
stop44
expect "grep -q \"updated to $VER (in $U, the copy ShadowMount+ runs)\" $T/inst1.txt && ! grep -q 'eboot usb old' $U/eboot.bin && grep -q '\"contentVersion\": \"$CVER\"' $U/sce_sys/param.json && [ ! -e $M/hb2 ]" "the payload: the copy ShadowMount+ runs (a USB folder) updated through the mount, no second copy"
SRV=$T/srv; mkdir -p $SRV
SPORT=$((18000 + RANDOM % 1900))
(cd "$SRV" && exec python3 -m http.server $SPORT --bind 127.0.0.1 >/dev/null 2>&1) &
rel44() { # tag contentVersion: a release of the USB copy with that tag, served as the newest
	rm -rf "${T:?}/rel" && mkdir -p $T/rel && cp -r $U $T/rel/PPSA99924 && rm -f $T/rel/PPSA99924/manifest.sha256
	echo "eboot $1" >$T/rel/PPSA99924/eboot.bin; ver44 $T/rel/PPSA99924 $2
	python3 tools/make_release_zip.py $T/rel/PPSA99924 PPSA99924 $SRV/FBNeoPS5-$1-PPSA99924.zip >/dev/null
	local sha size
	sha=$(sha256sum $SRV/FBNeoPS5-$1-PPSA99924.zip | cut -c1-64); size=$(stat -c %s $SRV/FBNeoPS5-$1-PPSA99924.zip)
	printf '{"tag_name":"%s","assets":[{"name":"FBNeoPS5-%s-PPSA99924.zip","size":%s,"digest":"sha256:%s","browser_download_url":"http://127.0.0.1:%s/FBNeoPS5-%s-PPSA99924.zip"}]}' $1 $1 $size $sha $SPORT $1 >$SRV/latest.json
}
rel44 v9.9 99.000.000
sums44 $T/homebrew/PPSA99924 >$T/home.sums
UPD="python3 tests/update_client.py $FBNEO_HELPER_PORT"
helper44() {
	rm -f $T/root/logs/helper.log
	env FBNEO_UPDATE_API=http://127.0.0.1:$SPORT/latest.json FBNEO_SYSTEM_EX=$SX FBNEO_SHADOWMNT=$M/shadowmnt FBNEO_USER_APP=$M/userapp FBNEO_PS5_ROOT=$T/root FBNEO_PS5_HOMEBREW=$T/homebrew FBNEO_PS5_APPMETA=$T/appmeta "$@" ASAN_OPTIONS=detect_leaks=0 timeout 120 "$HELPER" >"$T/helper.txt" 2>&1 &
	sleep 0.3
	waitfor44 $T/root/logs/helper.log 'listening on 127.0.0.1'
}
helper44 FBNEO_HOST_MOUNTS="$MNT"
expect "$UPD check $VER --until available,failed | grep -q '^available|9.9|' && $UPD install $VER --until done,failed | grep -q '^done|9.9|'" "the helper: 9.9 found, installed"
expect "grep -q \"$SX/app/PPSA99924 is a nullfs mount of $U (on $M/usb0, exfatfs, from /dev/da0s1): files go through $SX/app/PPSA99924\" $T/root/logs/helper.log" "the app runs from a USB drive's folder (a nullfs mount): found, written through the mount"
expect "grep -q 'eboot v9.9' $U/eboot.bin && grep -q '\"contentVersion\": \"99.000.000\"' $U/sce_sys/param.json" "... the update is in that folder"
expect "sums44 $T/homebrew/PPSA99924 | cmp -s - $T/home.sums" "... /data/homebrew's copy untouched (no second copy written)"
pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; sleep 0.3
I=$M/shadowmnt/img1/PPSA99924
rm -rf "${M:?}/shadowmnt" "${SX:?}/app/PPSA99924" && mkdir -p $M/shadowmnt/img1 && cp -r $U $I && ln -s $I $SX/app/PPSA99924
sums44 $I >$T/img.sums
helper44 FBNEO_HOST_MOUNTS="$SX/app/PPSA99924|nullfs|$I|rw;$M/shadowmnt/img1|ufs|/dev/lvd2|ro"
rel44 v9.10 99.100.000
expect "$UPD check 9.9 --until available,failed | grep -q '^available|9.10|' && $UPD install 9.9 --until done,failed | grep -q '^failed|.*image ShadowMount+ mounted'" "an image ShadowMount+ mounted can't take the update: refused, saying why"
expect "sums44 $I | cmp -s - $T/img.sums && [ -z \"\$(find $M -name '*.new')\" ]" "... nothing written into it"
pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; sleep 0.3
# a mount that can't be read as ShadowMount+'s (not nullfs): /data/homebrew, as 2.1 wrote (never worse than 2.1)
rm -f "${SX:?}/app/PPSA99924"; mkdir -p $SX/app/PPSA99924
helper44 FBNEO_HOST_MOUNTS="$SX/app/PPSA99924|tmpfs|tmpfs|rw"
rel44 v9.11 99.110.000
expect "$UPD check 9.10 --until available,failed | grep -q '^available|9.11|' && $UPD install 9.10 --until done,failed | grep -q '^done|9.11|' && grep -q 'eboot v9.11' $T/homebrew/PPSA99924/eboot.bin" "a mount that isn't ShadowMount+'s: /data/homebrew/PPSA99924, as 2.1"
pkill -f 'build/host/fbneo-ps5-(installer|helper)' 2>/dev/null; sleep 0.3
pkill -f "http.server $SPORT" 2>/dev/null
[ "$M" != "$T" ] && rm -rf "${M:?}"
# j. the declared release family, including development revisions in contentVersion's last field.
version_ok=$(python3 - "$VER" "$CVER" <<'PY'
import re, sys
version = re.fullmatch(r'(\d+)\.(\d+)(?:\.\d+)?(?:-[A-Za-z0-9.-]+)?', sys.argv[1])
content = re.fullmatch(r'(\d{2})\.(\d{3})\.(\d{3})', sys.argv[2])
print(int(bool(version and content and int(content[1]) == int(version[1]) and int(content[2]) == 10 * int(version[2]))))
PY
)
expect "[ '$version_ok' = 1 ]" "declared version $VER and contentVersion $CVER have the same release family"
fi

# ---------------------------------------------------------------- 2.7 ----------------------------------------------------
if want 45; then
echo "== 45. FinalBurn Neo 31979b6 (2.7, fbneo-ps5#12): the core merged, its Sega Model 1 and 2 and PlayStation boards, its threads"
H45=$WORK/h45 && rm -rf "$H45" && mkdir -p "$H45"
ASAN_OPTIONS=detect_leaks=0 TMPDIR=$H45 "$HEADLESS" list all >"$H45/list.txt" 2>"$H45/list.err"
expect "grep -q 'FBNeo 1.0.0.3, 9673 drivers' $H45/list.err && grep -q '^base 31979b66d737da69089171fbef5e94797f177b60 2026-12-28$' core-base.txt" "the core: FinalBurn Neo 1.0.0.3 at 31979b6 (2026-12-28), 9673 drivers, core-base.txt naming it"
o=$(awk -F'\t' '$6 ~ /^Model 2/' "$H45/list.txt" | wc -l); o1=$(awk -F'\t' '$6 ~ /^Model 1/' "$H45/list.txt" | wc -l)
o2=$(awk -F'\t' '$6 == "ZN-1" || $6 == "ZN-2" || $6 ~ /^System 1[012]$/' "$H45/list.txt" | wc -l)
expect "[ $o = 83 ] && [ $o1 = 14 ] && [ $o2 = 193 ]" "FinalBurn Neo's own Sega Model 2 ($o sets) and Model 1 ($o1), the ZN-1, ZN-2 and Namco System 10 to 12 boards ($o2)"
expect "[ ! -e ../src/burn/burn_parallel.cpp ] && [ ! -e ../src/burn/drv/sega/model2_vport.cpp ] && [ ! -e tests/test_cpus.cpp ] && [ ! -e frontend/fe_pool.h ]" "the port's own Model 2 (2.3 to 2.6: its driver, CPUs, renderer, worker threads and their tests) is gone"
# the only differences from upstream: burn_hdd (2.2 and upstream's), d_kinst.cpp's exit, thready.h's threads on the PS5,
# conc.cpp's bounds (the cheat files)
if git -C .. rev-parse -q --verify 31979b66d737da69089171fbef5e94797f177b60^{commit} >/dev/null 2>&1; then
	o=$(git -C .. diff --name-only 31979b66d737da69089171fbef5e94797f177b60 -- src makefile.burn_rules | LC_ALL=C sort | tr '\n' ' ')
	expect "[ '$o' = 'src/burn/burn_hdd.cpp src/burn/burn_hdd.h src/burn/devices/thready.h src/burn/drv/midway/d_kinst.cpp src/burner/conc.cpp ' ]" "FinalBurn Neo's sources as upstream has them but five files ($o)"
else
	echo "  (skipped: the git history doesn't have upstream's commit)"
fi
# thready.h: pthreads on the PS5 (BUILD_PS5, which the host's core build has too), at most four cores, 2 MB stacks
expect "grep -q 'defined(__APPLE__) || defined(BUILD_PS5) )' ../src/burn/devices/thready.h && grep -q 'if (n > 4) n = 4;' ../src/burn/devices/thready.h && grep -q 'pthread_attr_setstacksize(&attr, 2 << 20)' ../src/burn/devices/thready.h" "thready.h: FinalBurn Neo's worker threads on the PS5's pthreads (four cores at most, 2 MB stacks)"
if [ -f build/app/fbneo-pie.elf ] && command -v llvm-nm-18 >/dev/null; then
	expect "llvm-nm-18 -u build/app/fbneo-pie.elf 2>/dev/null | grep -qw sem_init" "  the PS5 app imports sem_init: thready.h built with its threads, not its single-thread fallback"
fi
# the PlayStation CPU's recompiler (memory written and run) left out: the interpreter
expect "[ -s build/host/core/src/cpu/psx/psx.o ] && nm build/host/core/src/cpu/psx/psx.o | grep -q ' T ' && ! nm build/host/core/src/cpu/psx/psx.o | grep -qw mmap && grep -q -- '-DPSX_NO_DRC' core.mk" "the PlayStation CPU without its recompiler (no executable memory asked for: PSX_NO_DRC)"
mkset ts2
o=$(ASAN_OPTIONS=detect_leaks=0 TMPDIR=$H45 "$HEADLESS" run "$SETS/ts2" ts2 30 --state 2>"$H45/ts2.err"); rc=$?
expect "[ $rc = 0 ] && echo '$o' | grep -q 'state replay same' && ! grep -q 'AddressSanitizer\|runtime error' $H45/ts2.err" "a ZN-1 board on a stand-in set (Battle Arena Toshinden 2): starts, runs, replays a state ($(echo "$o" | head -1 | cut -c1-60))"
# Namco System 10's MP3 decoder: dr_mp3, built in by samples.cpp (INCLUDE_FLACMP3_SUPPORT) without its file functions
expect "nm build/host/core/src/burn/snd/samples.o | grep -q ' T drmp3dec_decode_frame' && ! nm build/host/core/src/burn/snd/samples.o | grep -q 'drmp3_init_file'" "dr_mp3 in the core (Namco System 10's MP3 decoder), without its file functions"
# the soundtrack packs and the artwork of FinalBurn Neo stay off: the picture keeps the game's own size
expect "grep -q 'bBurnOstEnable = 0;' frontend/fe_burn.cpp && grep -q 'bBurnArtworkEnable = 0;' frontend/fe_burn.cpp" "FinalBurn Neo's soundtrack packs and artwork stay off (the games as in 2.6)"
fi

if want 46; then
echo "== 46. Daytona USA (2.3; FinalBurn Neo's own driver since 2.7) on stand-in sets: the sets and the I/O board's, states, the controls to the picture, the board ROM, the country"
H46=$WORK/h46 && rm -rf "$H46" && mkdir -p "$H46"
# a. each set starts, runs and replays a state under ASan and UBSan (stand-in ROMs: the CPUs run what the pattern
#    decodes to; 2.7: FinalBurn Neo's Model 2, 40 frames, its interpreters being slow under the sanitizers)
for g in daytona daytonase daytona93 daytonas; do
	mkset $g
	o=$(TMPDIR=$H46 "$HEADLESS" run "$SETS/$g" $g 40 --state 2>"$WORK/h46-$g.err"); rc=$?
	expect "[ $rc = 0 ] && echo '$o' | grep -q 'picture 496x384 .* fps 57.52 aspect 1.3333 buttons 8' && echo '$o' | grep -q 'state replay same' && ! grep -q 'AddressSanitizer\|runtime error' $WORK/h46-$g.err" "$g: $(echo "$o" | head -1 | cut -c1-80)"
done
o=$("$HEADLESS" list all 2>/dev/null | awk -F'\t' '$1 ~ /^dayton|^model1io$/ {print $1 "=" $2 "=" $3}' | LC_ALL=C sort | tr '\n' ' ')
expect "[ '$o' = 'daytona93=daytona=model1io daytona==model1io daytonagtx=daytona=model1io daytonam=daytona=model1io daytonas=daytona=model1io daytonase=daytona=model1io model1io== ' ]" "daytona the parent, five clones (2.7: the GTX 2004 and To The MAXX hacks too), the Model 1 I/O board set beside them ($o)"
# b. the controls reach the game through the I/O board: stand-in programs (tests/make_model2_standin.py) for the I/O
#    board's Z80 (the A/D converter's channels 0 and 1, IN0 -> the dual port RAM) and the i960 (those bytes -> the
#    background colour: red the steering, green IN0's low bits, blue the accelerator)
python3 tests/make_model2_standin.py "$WORK/m2prog" >/dev/null
if [ ! -f "$SETS/daytona-prog/daytona.zip" ]; then
	mkdir -p "$SETS/daytona-prog"
	ASAN_OPTIONS=detect_leaks=0 $FAKE daytona "$SETS/daytona-prog" --put "epr-16722a.12=$WORK/m2prog/i960-lo.bin" \
		--put "epr-16723a.13=$WORK/m2prog/i960-hi.bin" --put "epr-14869c.25=$WORK/m2prog/io-z80.bin" >/dev/null 2>&1
fi
px46() { # input -> "r,g,b" of the picture's middle
	TMPDIR=$H46 "$HEADLESS" run "$SETS/daytona-prog" daytona 90 "$H46/p.ppm" --input "$1" >/dev/null 2>>"$H46/err.txt"
	python3 -c "import sys; d=open(sys.argv[1],'rb').read().split(b'\n',3); w,h=map(int,d[1].split()); o=(192*w+248)*3; print('%d,%d,%d' % tuple(d[3][o:o+3]))" "$H46/p.ppm"
}
c=$(px46 stick_x=0); l=$(px46 stick_x=-128); r=$(px46 stick_x=127)
expect "[ '$l' = 0,245,0 ] && [ '$c' = 85,245,0 ] && [ '$r' = 213,245,0 ]" "the steering (left stick) reaches the game: left, middle, right ($l / $c / $r)"
h=$(px46 stick_x=0,pressure1=128); f=$(px46 stick_x=0,pressure1=255); d=$(px46 stick_x=0,fire1=1)
expect "[ '$h' = 85,245,85 ] && [ '$f' = 85,245,213 ] && [ '$d' = 85,245,213 ]" "the accelerator: a trigger half and fully pressed, a digital button all the way ($h / $f / $d)"
k=$(px46 stick_x=0,coin=1); s=$(px46 stick_x=0,start=1)
expect "[ '$k' = 85,234,0 ] && [ '$s' = 85,74,0 ]" "coin and start (IN0's bits 0 and 4, active low) reach the game ($k / $s)"
expect "! grep -q 'AddressSanitizer\|runtime error' $H46/err.txt" "no sanitizer reports"
# (2.3 review) a trigger's pressure reaches Sega Model 2's pedals only: Out Run's accelerator (an analog fire 1 too)
# keeps 2.2's digital values (0001 up, ffff pressed) wherever the trigger is (2.7: FinalBurn Neo's Model 1 and Model 2,
# Sega's "other" hardware named by their system)
mkset outrun
inp46() { TMPDIR=$H46 "$HEADLESS" run "$SETS/$1" $2 5 --input "$3" --inputs 2>/dev/null | awk -F'\t' -v n="$4" '$1 == "input" && $2 == n {print $4}'; }
o1=$(inp46 outrun outrun pressure1=128 Accelerator); o2=$(inp46 outrun outrun pressure1=128,fire1=1 Accelerator)
d1=$(inp46 daytona-prog daytona pressure1=128 "P1 Accelerator")
expect "[ '$o1' = 0001 ] && [ '$o2' = ffff ] && [ '$d1' = 0201 ]" "the trigger's pressure: Daytona USA's accelerator half way ($d1), Out Run's accelerator digital as in 2.2 ($o1 / $o2)"
# c. the I/O board's ROMs: missing (no model1io.zip, not in the game's zip) -> said so; in the game's zip -> found (2.7:
#    FinalBurn Neo's model1io set: epr-14869.25, Virtua Racing's, is the one it needs, Daytona USA's epr-14869c.25 an
#    option of it that the game loads)
mkdir -p "$H46/noio" "$H46/inzip"
cp "$SETS/daytona-prog/daytona.zip" "$H46/noio/"
TMPDIR=$H46 "$HEADLESS" run "$H46/noio" daytona 10 >"$H46/noio.txt" 2>/dev/null
expect "grep -q 'LOAD FAILED: Missing ROMs for daytona: epr-14869.25. FBNeo PS5 looked in daytona.zip, model1io.zip' $H46/noio.txt" "no I/O board ROMs: the message names epr-14869.25 (FinalBurn Neo's set needs it) and where it was looked for"
cp "$SETS/daytona-prog/daytona.zip" "$H46/inzip/"
python3 - "$SETS/daytona-prog/model1io.zip" "$H46/inzip/daytona.zip" <<'PY'
import sys, zipfile
with zipfile.ZipFile(sys.argv[1]) as board, zipfile.ZipFile(sys.argv[2], 'a', compression=zipfile.ZIP_DEFLATED) as game:
    for name in ('epr-14869.25', 'epr-14869c.25'):
        game.writestr(name, board.read(name))
PY
o=$(TMPDIR=$H46 "$HEADLESS" run "$H46/inzip" daytona 30 "$H46/inzip.ppm" 2>/dev/null)
expect "echo '$o' | grep -q 'picture 496x384' && $CHECK $H46/inzip.ppm 248 192 85 245 0 >/dev/null" "the I/O board's ROMs in daytona.zip (no model1io.zip): found by their CRCs, and it runs"
# d. the country (2.7: done by fe_burn.cpp for FinalBurn Neo's driver, which answers for the link board itself: the Link
#    ID is left as it is): a saved I/O board EEPROM that says JPN is made USA (0x7c, following the country, too), its
#    CRC made again; the rest of it is kept
mkdir -p "$H46/fbneo-headless"
python3 - "$H46/fbneo-headless/daytona.nv" <<'PY'
import sys
b = bytearray(128)
b[0:8] = b'SEGA\x40\x82\x02\x00'
for i in range(10, 128):
    b[i] = (i * 7) & 0xff
b[0x0b] = 1
b[0x1b] = b[0x7c] = 1 # (country JPN: made USA)
c = 0
for x in b[0x0a:0x80]:
    c ^= x << 8
    for _ in range(8):
        c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
b[8], b[9] = c & 0xff, c >> 8
open(sys.argv[1], 'wb').write(b)
PY
TMPDIR=$H46 "$HEADLESS" run "$SETS/daytona-prog" daytona 10 >/dev/null 2>"$H46/link.txt"
o=$(python3 - "$H46/fbneo-headless/daytona.nv" <<'PY'
import sys
b = open(sys.argv[1], 'rb').read()
c = 0
for x in b[0x0a:0x80]:
    c ^= x << 8
    for _ in range(8):
        c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
same = all(b[i] == (i * 7) & 0xff for i in range(10, 128) if i not in (0x0b, 0x1b, 0x7c))
print('link %d country %d 7c %d crc %s rest %s' % (b[0x0b], b[0x1b], b[0x7c], 'ok' if c == b[8] | (b[9] << 8) else 'BAD', 'kept' if same else 'CHANGED'))
PY
)
expect "[ '$o' = 'link 1 country 0 7c 0 crc ok rest kept' ] && grep -q 'country JPN: set to USA' $H46/link.txt && ! grep -q 'reset' $H46/link.txt" "JPN in the saved EEPROM: USA as the game starts (no reset), the CRC made again, the Link ID and the rest kept ($o)"
# d2. the first start (a blank EEPROM): the game writes its factory settings (here a synthetic block through the
#    host-only FBNEO_HOST_M2_FACTORY, at frame 8), fe_burn.cpp makes them USA (byte 0x7c with the country when it
#    follows it), the CRC made again, and resets once; a block with nothing to change is kept, no reset
fact46() { # <link> <country> <0x7c> <out>
python3 - "$@" <<'PY'
import sys
link, country, b7c, out = int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
b = bytearray(128)
b[0:8] = b'SEGA\x40\x82\x02\x00'
for i in range(10, 128):
    b[i] = (i * 5 + 3) & 0xff
b[0x0b], b[0x1b], b[0x7c] = link, country, b7c
c = 0
for x in b[0x0a:0x80]:
    c ^= x << 8
    for _ in range(8):
        c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
b[8], b[9] = c & 0xff, c >> 8
open(out, 'wb').write(b)
PY
}
first46() { # <link> <country> <0x7c> -> "link L country C 7c X crc ok|BAD rest kept|CHANGED resets N"
	fact46 "$1" "$2" "$3" "$H46/factory.bin"
	rm -f "$H46/fbneo-headless/daytona.nv"*
	FBNEO_HOST_M2_FACTORY="$H46/factory.bin" TMPDIR=$H46 "$HEADLESS" run "$SETS/daytona-prog" daytona 40 >/dev/null 2>"$H46/first.txt"
	python3 - "$H46/fbneo-headless/daytona.nv" "$(grep -c "the first start's settings changed: reset" "$H46/first.txt")" <<'PY'
import sys
b = open(sys.argv[1], 'rb').read()
c = 0
for x in b[0x0a:0x80]:
    c ^= x << 8
    for _ in range(8):
        c = ((c << 1) ^ 0x1021) & 0xffff if c & 0x8000 else (c << 1) & 0xffff
same = b[0:8] == b'SEGA\x40\x82\x02\x00' and all(b[i] == (i * 5 + 3) & 0xff for i in range(10, 128) if i not in (0x0b, 0x1b, 0x7c))
print('link %d country %d 7c %d crc %s rest %s resets %s' % (b[0x0b], b[0x1b], b[0x7c], 'ok' if c == b[8] | (b[9] << 8) else 'BAD',
    'kept' if same else 'CHANGED', sys.argv[2]))
PY
}
o=$(first46 1 1 1)
expect "[ '$o' = 'link 1 country 0 7c 0 crc ok rest kept resets 1' ] && grep -q 'the factory settings written: country 1, byte 0x7c 1' $H46/first.txt" "the first start, factory settings JPN (Link ID Master): USA, the CRC made again, the rest kept, one reset ($o)"
o=$(first46 0 2 2)
expect "[ '$o' = 'link 0 country 0 7c 0 crc ok rest kept resets 1' ] && grep -q 'country EXPORT: set to USA' $H46/first.txt" "the first start, factory settings EXPORT: USA, one reset ($o)"
o=$(first46 0 1 5)
expect "[ '$o' = 'link 0 country 0 7c 5 crc ok rest kept resets 1' ]" "the first start, JPN with byte 0x7c not following it: USA, byte 0x7c kept, one reset ($o)"
o=$(first46 1 0 0)
expect "[ '$o' = 'link 1 country 0 7c 0 crc ok rest kept resets 0' ]" "the first start, factory settings Master and USA: kept as they are, no reset (the Link ID is FinalBurn Neo's driver's) ($o)"
# d3. a saved EEPROM that says EXPORT (a test menu choice) is USA again at the next start; one that says USA is left as
#     it is, byte for byte
for c in 2 0; do
	fact46 0 $c $c "$H46/fbneo-headless/daytona.nv"
	cp "$H46/fbneo-headless/daytona.nv" "$H46/saved.bin"
	TMPDIR=$H46 "$HEADLESS" run "$SETS/daytona-prog" daytona 10 >/dev/null 2>"$H46/saved.txt"
	o=$(python3 -c "import sys; b = open(sys.argv[1], 'rb').read(); print('country %d 7c %d' % (b[0x1b], b[0x7c]))" "$H46/fbneo-headless/daytona.nv")
	if [ $c = 2 ]; then
		expect "[ '$o' = 'country 0 7c 0' ] && grep -q 'country EXPORT: set to USA' $H46/saved.txt" "a saved EXPORT: USA at the next start ($o)"
	else
		expect "cmp -s $H46/saved.bin $H46/fbneo-headless/daytona.nv && ! grep -q 'set to' $H46/saved.txt" "a saved USA: kept byte for byte ($o)"
	fi
done
# e. the DAT has the sets and the board set, the device ROM in it
D46=dat/fbneo-ps5-arcade.dat
expect "grep -q '<game name=\"daytona\" romof=\"model1io\" ' $D46 && grep -q '<game name=\"daytonase\" cloneof=\"daytona\" romof=\"daytona\" ' $D46 && grep -q '<game name=\"daytona93\" cloneof=\"daytona\"' $D46 && grep -q '<game name=\"daytonas\" cloneof=\"daytona\"' $D46 && grep -q '<game isbios=\"yes\" name=\"model1io\" ' $D46 && grep -q '<rom name=\"epr-14869c.25\" size=\"65536\" crc=\"24b68e64\"/>' $D46" "the DAT: daytona (romof model1io), its clones, the model1io board set with epr-14869c.25"
fi

if want 47; then
echo "== 47. Daytona USA in the app (2.3; FinalBurn Neo's driver since 2.7): the Driving layout, the pedals' trigger pressure, buttons 7 and 8, no threads"
T=$(newroot t47)
cp "$SETS/daytona-prog/"*.zip "$T/root/roms/"
# Auto on a game with pedals: Driving. R2 half pressed (the trigger at 128): the accelerator half way (blue 85)
rc=$(FBNEO_HOST_TRIGGERS=128 run "$T" "0:0;150:$R2;$(QUITAT 250)" "100,200" "$T/root/roms/daytona.zip")
expect "[ $rc = 0 ] && grep -q 'buttons (general layout) Auto = Driving: 1=R2 2=L2 3=R1 4=L1 5=Square 6=Triangle 7=Circle 8=Cross coin=Touchpad start=OPTIONS' $T/root/logs/boot.log" "Auto on Daytona USA: the Driving layout (pedals on R2 L2, gears on R1 L1, the four views, buttons 7 and 8)"
expect "grep -q 'running daytona \"Daytona USA (Revision A)\" (Model 2), 57.520 fps (paced by the sound), aspect 1.3333, 8 button(s)' $T/root/logs/boot.log" "57.52 fps (paced by the sound), 4:3, 8 buttons"
expect "$CHECK $T/dump/flip00100.ppm 960 540 85 245 0 >/dev/null && $CHECK $T/dump/flip00200.ppm 960 540 85 245 85 >/dev/null" "R2 half pressed: the accelerator half way (the trigger's pressure, not a button)"
nosan "$T"
# a custom layout: buttons 7 and 8 from fbneo-ps5.ini; the accelerator on Cross (a digital button on the pedal: all
# the way)
T=$(newroot t47b)
cp "$SETS/daytona-prog/"*.zip "$T/root/roms/"
printf 'layout=3\nbtn_1=0\nbtn_7=4\nbtn_8=5\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;150:$CROSS;$(QUITAT 250)" "100,200" "$T/root/roms/daytona.zip")
expect "[ $rc = 0 ] && grep -q 'buttons (general layout) Custom: 1=Cross .* 7=L1 8=R1 coin=Touchpad start=OPTIONS' $T/root/logs/boot.log && $CHECK $T/dump/flip00200.ppm 960 540 85 245 213 >/dev/null" "Custom: buttons 7 and 8 from fbneo-ps5.ini (btn_7, btn_8); Cross on the accelerator: all the way"
expect "grep -q '^btn_7=4$' $T/root/fbneo-ps5.ini && grep -q '^btn_8=5$' $T/root/fbneo-ps5.ini" "fbneo-ps5.ini keeps btn_7 and btn_8"
nosan "$T"
# a system that refuses the app's threads (FBNEO_HOST_NO_THREADS): the game still runs, the same picture (2.7: the 3D's
# worker threads are FinalBurn Neo's own, thready.h)
T=$(newroot t47c)
cp "$SETS/daytona-prog/"*.zip "$T/root/roms/"
rc=$(FBNEO_HOST_NO_THREADS=1 run "$T" "0:0;$(QUITAT 150)" "100" "$T/root/roms/daytona.zip")
expect "[ $rc = 0 ] && grep -q 'running daytona' $T/root/logs/boot.log && $CHECK $T/dump/flip00100.ppm 960 540 85 245 0 >/dev/null" "no threads allowed for the app: the game runs, the same picture"
fi

if want 48; then
echo "== 48. TATE mode (2.5, fbneo-ps5#7): the picture turned for a screen on its side, the vertical games or every game"
# the tate-test program: red, with a blue band along the top of Pac-Man's upright screen (its two top tile rows)
TATE_PAC="--put pacman.6e=tests/data/tate-test.6e --put 82s123.7f=tests/data/tate-test.7f --put 82s126.4a=tests/data/tate-test.4a --put pacman.5e= --put pacman.5f="
TATE_PON="--put ppokoj1.bin=tests/data/tate-test.6e --put 82s123.7f=tests/data/tate-test.7f --put 82s126.4a=tests/data/tate-test.4a --put ppoko9.bin= --put ppoko10.bin="
# Dream Shopper: the same board, vertical and not flipped (its upright picture is the driver's turned counter-clockwise)
TATE_DRM="--put red_1.50=tests/data/tate-test.6e --put 6331-1.6=tests/data/tate-test.7f --put 6301-1.37=tests/data/tate-test.4a"
for g in pacman ponpoko dremshpr; do
	if [ ! -d "$SETS/tate-$g" ]; then
		mkdir -p "$SETS/tate-$g"
		case $g in pacman) P=$TATE_PAC ;; ponpoko) P=$TATE_PON ;; *) P=$TATE_DRM ;; esac
		ASAN_OPTIONS=detect_leaks=0 $FAKE $g "$SETS/tate-$g" $P >/dev/null 2>&1 || echo "  (could not make the set tate-$g)"
	fi
done
BAND="python3 $PWD/tests/check_band.py"
tate_run() { # name game tate -> $T
	T=$(newroot $1)
	cp "$SETS/tate-$2/"*.zip "$T/root/roms/"
	echo "tate=$3" >>"$T/root/fbneo-ps5.ini"
	rc=$(run "$T" "0:0;$(QUITAT 100)" "90" "$T/root/roms/$2.zip")
}
# Pac-Man is vertical and flipped: upright, its picture is the driver's turned clockwise
tate_run t48a pacman 0
expect "[ $rc = 0 ] && grep -q 'picture 224x288' $T/root/logs/boot.log && grep -q -- '-> [0-9]*,0 810x1080' $T/root/logs/boot.log && ! grep -q 'TATE' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log top >/dev/null" "off: Pac-Man upright, 3:4, the band at its top"
nosan "$T"
tate_run t48b pacman 1
expect "[ $rc = 0 ] && grep -q 'running pacman .* aspect 1.3333' $T/root/logs/boot.log && grep -q 'TATE mode (Vertical games, screen turned right): the picture turned a quarter turn counter-clockwise' $T/root/logs/boot.log && grep -q 'picture 288x224' $T/root/logs/boot.log && grep -q -- '-> 240,0 1440x1080' $T/root/logs/boot.log" "vertical games, screen turned right: Pac-Man turned a quarter turn counter-clockwise, 4:3 on the screen (1440x1080)"
expect "$BAND $T/dump/flip00090.ppm $T/root/logs/boot.log left >/dev/null" "  its top (the band) on the left: the top of a screen turned clockwise"
nosan "$T"
tate_run t48c pacman 2
expect "[ $rc = 0 ] && grep -q 'the picture turned a quarter turn clockwise' $T/root/logs/boot.log && grep -q -- '-> 240,0 1440x1080' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log right >/dev/null" "vertical games, screen turned left: the band on the right (the top of a screen turned counter-clockwise)"
nosan "$T"
# Ponpoko is horizontal: the same program, the band where the driver draws it (its left)
tate_run t48d ponpoko 1
expect "[ $rc = 0 ] && grep -q 'TATE mode on: the picture as it is (for the vertical games: this one is horizontal)' $T/root/logs/boot.log && grep -q 'running ponpoko .* aspect 1.3333' $T/root/logs/boot.log && grep -q -- '-> 240,0 1440x1080' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log left >/dev/null" "vertical games only: a horizontal game stays as it is"
nosan "$T"
tate_run t48e ponpoko 3
expect "[ $rc = 0 ] && grep -q 'TATE mode (Every game, screen turned right): the picture turned a quarter turn counter-clockwise' $T/root/logs/boot.log && grep -q 'running ponpoko .* aspect 0.7500' $T/root/logs/boot.log && grep -q 'picture 224x288' $T/root/logs/boot.log && grep -q -- '-> [0-9]*,0 810x1080' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log bottom >/dev/null" "every game, screen turned right: Ponpoko turned counter-clockwise (3:4, its left side at the bottom)"
nosan "$T"
tate_run t48f ponpoko 4
expect "[ $rc = 0 ] && grep -q 'the picture turned a quarter turn clockwise' $T/root/logs/boot.log && grep -q -- '-> [0-9]*,0 810x1080' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log top >/dev/null" "every game, screen turned left: Ponpoko turned clockwise (its left side at the top)"
nosan "$T"
# a vertical game that isn't flipped (Dream Shopper: the band at the bottom of its upright picture): each side, and "every
# game" turns it as "vertical games" does
tate_run t48i dremshpr 0
expect "[ $rc = 0 ] && grep -q 'running dremshpr .* aspect 0.7500' $T/root/logs/boot.log && grep -q -- '-> [0-9]*,0 810x1080' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log bottom >/dev/null" "off: a vertical game that isn't flipped, upright (the band at the bottom)"
nosan "$T"
tate_run t48j dremshpr 1
expect "[ $rc = 0 ] && grep -q 'the picture turned a quarter turn counter-clockwise' $T/root/logs/boot.log && grep -q -- '-> 240,0 1440x1080' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log right >/dev/null" "  screen turned right: turned counter-clockwise (the band on the right: the bottom of a screen turned clockwise)"
nosan "$T"
tate_run t48k dremshpr 2
expect "[ $rc = 0 ] && grep -q 'the picture turned a quarter turn clockwise' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log left >/dev/null" "  screen turned left: turned clockwise (the band on the left)"
nosan "$T"
tate_run t48l dremshpr 3
expect "[ $rc = 0 ] && grep -q 'TATE mode (Every game, screen turned right): the picture turned a quarter turn counter-clockwise' $T/root/logs/boot.log && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log right >/dev/null" "  every game, screen turned right: the same as for the vertical games"
nosan "$T"
# from the pause menu (Settings, Down x3 from Shader: TATE mode, Right): the paused picture turned at once, behind the
# menu; the game goes on turned; kept in fbneo-ps5.ini
T=$(newroot t48g)
cp "$SETS/tate-pacman/"*.zip "$T/root/roms/"
echo "menu_tate=0" >>"$T/root/fbneo-ps5.ini" # (2.7: the menus upright, the picture seen beside them; group 52 turns them)
P=$(PAUSE_SETTINGS 60 3 $RIGHT)
RT=$(echo "$P" | tr ';' '\n' | grep ":$RIGHT\$" | cut -d: -f1)
rc=$(run "$T" "0:0;$P;$(QUITAT 300)" "$((RT + 6)),280" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '^tate=1$' $T/root/fbneo-ps5.ini && grep -q 'TATE mode (Vertical games, screen turned right): the picture turned' $T/root/logs/boot.log" "the pause menu's Settings: TATE mode changed, kept in fbneo-ps5.ini"
expect "$BAND $T/dump/flip$(printf %05d $((RT + 6))).ppm $T/root/logs/boot.log left >/dev/null" "  the paused picture behind the menu turned at once"
expect "$BAND $T/dump/flip00280.ppm $T/root/logs/boot.log left >/dev/null" "  and the game goes on turned"
nosan "$T"
# a damaged value: kept within the choices
T=$(newroot t48h)
cp "$SETS/tate-pacman/"*.zip "$T/root/roms/"
echo "tate=-3" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(QUITAT 100)" "90" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '^tate=0$' $T/root/fbneo-ps5.ini && $BAND $T/dump/flip00090.ppm $T/root/logs/boot.log top >/dev/null" "tate=-3 in fbneo-ps5.ini: off"
nosan "$T"
fi

if want 49; then
echo "== 49. the list view (2.6, fbneo-ps5#9): the touch pad, a page of games with the cover beside it, and Square's other pictures"
T=$(newroot t49)
REPO=FBNeo_-_Arcade_Games
mkdir -p "$T/srv/$REPO/Named_Boxarts" "$T/srv/$REPO/Named_Titles" "$T/srv/$REPO/Named_Snaps"
python3 - "$T/srv/$REPO" <<'PY'
import sys
from PIL import Image
r = sys.argv[1]
Image.new('RGB', (512, 700), (255, 0, 0)).save(r + '/Named_Boxarts/Puck Man (Japan, set 1).png')
Image.new('RGB', (640, 480), (0, 0, 255)).save(r + '/Named_Titles/Pac-Man (Midway).png')
Image.new('RGB', (640, 480), (0, 255, 0)).save(r + '/Named_Snaps/Puck Man (Japan, set 1).png')
PY
addset pacman "$T/root/roms"
addset ponpoko "$T/root/roms"
echo "shelf_view=1" >>"$T/root/fbneo-ps5.ini"
PORT=18093
(cd "$T/srv" && exec python3 -m http.server $PORT --bind 127.0.0.1 >/dev/null 2>&1) &
SRVPID=$!
sleep 1
# the list (P: Pac-Man, Ponpoko): Square three times on Pac-Man (title screen, screenshot, flyer), Down, Square on
# Ponpoko (no title screen on the server), the touch pad (the shelf)
rc=$(OFFLINE= COVER_URL="http://127.0.0.1:$PORT/\${repo}/\${kind}/\${name}.png" FBNEO_HOST_REALTIME=1 run "$T" \
	"0:0;220:$SQUARE;222:0;340:$SQUARE;342:0;460:$SQUARE;462:0;570:$DOWN;572:0;580:$SQUARE;582:0;710:$TOUCH;712:0;$(SHELFQUIT_AT 780)" \
	"200,330,450,560,700,760")
kill $SRVPID 2>/dev/null
B=$T/root/logs/boot.log
expect "[ $rc = 0 ]" "exit code 0 (got $rc)"
expect "grep -q '\[shelf\] hint (size 3): .*Browse.*Letter.*Page.*Cover art.*Shelf .*Quit\$' $B" "the list's hints: Up / Down browse, Left / Right the letter, L2 / R2 a page, the touch pad the shelf"
expect "$CHECK $T/dump/flip00200.ppm 50 236 170 150 255 12 >/dev/null" "the first row (Pac-Man) is the selected one"
expect "$CHECK $T/dump/flip00200.ppm 1495 432 red >/dev/null" "  and its cover is beside the list: the flyer (its parent's, red)"
expect "cmp -s '$T/root/covers/FBNeo-Titles/Pac-Man (Midway).png' '$T/srv/$REPO/Named_Titles/Pac-Man (Midway).png' && $CHECK $T/dump/flip00330.ppm 1495 432 blue >/dev/null" "Square: the title screen, downloaded into covers/FBNeo-Titles and shown (blue)"
expect "cmp -s '$T/root/covers/FBNeo-Snaps/Pac-Man (Midway).png' '$T/srv/$REPO/Named_Snaps/Puck Man (Japan, set 1).png' && $CHECK $T/dump/flip00450.ppm 1495 432 green >/dev/null" "Square again: a screenshot (its parent's, green), in covers/FBNeo-Snaps"
expect "$CHECK $T/dump/flip00560.ppm 1495 432 red >/dev/null" "Square again: the flyer"
expect "grep -q 'pacman: cover Title screen' $B && grep -q 'pacman: cover Screenshot' $B && grep -q 'pacman: cover Flyer' $B" "  each change logged"
expect "! grep -q '^pacman ' $T/root/covers/art.txt && grep -q '^ponpoko title$' $T/root/covers/art.txt" "covers/art.txt: Ponpoko's title screen kept, Pac-Man back on its flyer (not listed)"
expect "[ -f $T/root/covers/FBNeo-Titles/Ponpoko.missing ]" "Ponpoko has no title screen on the server: remembered (.missing)"
expect "grep -q '\[shelf\] view: shelf' $B && grep -q '^shelf_view=0$' $T/root/fbneo-ps5.ini && grep -q '\[shelf\] hint (size 3): .*Skip 10.*Cover art.*List .*Quit\$' $B" "the touch pad: back to the shelf, kept in fbneo-ps5.ini"
nosan "$T"
# a damaged value: kept within the choices; art.txt lines that aren't a set and a choice are skipped
T=$(newroot t49b)
addset ponpoko "$T/root/roms"
mkdir -p "$T/root/covers"
printf 'shelf_view=7\ncovers_download=0\n' >>"$T/root/fbneo-ps5.ini"
printf '# a comment\nponpoko snap\nbad\nx y z\n' >"$T/root/covers/art.txt"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 60)" "")
expect "[ $rc = 0 ] && grep -q '^shelf_view=1$' $T/root/fbneo-ps5.ini && grep -q '1 set(s) with a title screen or a screenshot' $T/root/logs/boot.log" "shelf_view=7: the list; art.txt read (one set)"
nosan "$T"
fi

if want 51; then
echo "== 51. borders (2.6, fbneo-ps5#8): the set's own, its parent's, the default frame, the download asked of the helper, behind the pause menu, none in TATE mode"
mkdir -p "$WORK/bezels"
# stand-in bezels: 1920x1080, opaque blue or green, with an upright (3:4) clear window at 600,60 720x960
python3 - "$WORK/bezels" <<'PY'
import sys
from PIL import Image, ImageDraw
d = sys.argv[1]
for name, colour in (("blue", (0, 0, 255, 255)), ("green", (0, 255, 0, 255))):
    im = Image.new('RGBA', (1920, 1080), colour)
    ImageDraw.Draw(im).rectangle([600, 60, 1319, 1019], fill=(0, 0, 0, 0))
    im.save(d + '/' + name + '.png')
PY
bezel_root() { # name border [files...]: a root with Pac-Man, Border = $2, and borders/FBNeo/<file>=<colour> pictures
	local name=$1 border=$2
	shift 2
	T=$(newroot $name)
	addset pacman "$T/root/roms"
	echo "border=$border" >>"$T/root/fbneo-ps5.ini"
	mkdir -p "$T/root/borders/FBNeo"
	for f in "$@"; do cp "$WORK/bezels/${f#*=}.png" "$T/root/borders/FBNeo/${f%=*}.png"; done
}
# the pause menu at 120 (a frame dumped behind it), then Up to Quit, Cross
PAUSEQUIT="0:0;120:$L3R3;122:0;150:$UP;152:0;160:$CROSS;162:0"
bezel_root t50a 1 puckman=blue
rc=$(run "$T" "$PAUSEQUIT" "90,140" "$T/root/roms/pacman.zip")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[border\] pacman -> FBNeo/puckman.png (parent): window 600,60 720x960' $B" "Auto: a clone (Pac-Man) gets its parent's border (puckman.png), its upright window found"
expect "$CHECK $T/dump/flip00090.ppm 100 540 0 0 255 8 >/dev/null && $CHECK $T/dump/flip00090.ppm 960 540 red >/dev/null" "  the art around the picture, the picture in the window"
expect "grep -q -- '-> 600,60 720x960, border window 600,60 720x960' $B" "  the picture fills the window"
expect "$CHECK $T/dump/flip00140.ppm 100 540 0 0 63 10 >/dev/null" "  behind the pause menu: the border, darkened with the picture"
expect "[ ! -e $T/root/borders/priority.txt ]" "  a border of its own (the parent's): nothing asked of the helper"
nosan "$T"
bezel_root t50b 1 puckman=blue pacman=green
rc=$(run "$T" "$PAUSEQUIT" "90" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '\[border\] pacman -> FBNeo/pacman.png (own file)' $T/root/logs/boot.log && $CHECK $T/dump/flip00090.ppm 100 540 0 255 0 8 >/dev/null" "the set's own border first (pacman.png, green)"
nosan "$T"
bezel_root t50c 2 pacman=green
rc=$(run "$T" "$PAUSEQUIT" "90" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '\[border\] pacman -> built-in (built-in)' $T/root/logs/boot.log && $CHECK $T/dump/flip00090.ppm 960 540 red >/dev/null" "Default frame: the built-in frame, even with a border of the game's own"
nosan "$T"
# Auto with nothing in the folder: the built-in frame, The Bezel Project's border asked of the helper (borders/
# priority.txt); when the picture lands (copied here, as the helper would), it is put up while the game runs
bezel_root t50d 1
(for i in $(seq 1 200); do if [ -s "$T/root/borders/priority.txt" ]; then sleep 0.5; cp "$WORK/bezels/blue.png" "$T/root/borders/FBNeo/pacman.png.tmp" && mv "$T/root/borders/FBNeo/pacman.png.tmp" "$T/root/borders/FBNeo/pacman.png"; break; fi; sleep 0.05; done) &
rc=$(FBNEO_BORDER_URL=http://127.0.0.1:9/bz/ FBNEO_HOST_REALTIME=1 run "$T" "0:0;$(QUITAT 300)" "60,280" "$T/root/roms/pacman.zip")
wait
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[border\] pacman -> built-in (built-in)' $B" "Auto, nothing in the folder: the built-in frame first"
expect "[ \"\$(cat $T/root/borders/priority.txt)\" = \"\$(printf 'FBNeo/pacman.png\thttp://127.0.0.1:9/bz/pacman.png')\" ] && grep -q 'pacman: asking the helper for FBNeo/pacman.png' $B" "  The Bezel Project's border asked of the helper: borders/priority.txt, by the set's name"
expect "grep -q '\[border\] pacman -> FBNeo/pacman.png (downloaded)' $B && $CHECK $T/dump/flip00280.ppm 100 540 0 0 255 8 >/dev/null" "  the picture landed: put up while the game runs"
nosan "$T"
bezel_root t50e 1
echo "border_download=0" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(QUITAT 100)" "" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '\[border\] pacman -> built-in (built-in)' $T/root/logs/boot.log && [ ! -e $T/root/borders/priority.txt ]" "border_download=0: nothing asked of the helper"
nosan "$T"
bezel_root t50f 1 puckman=blue
echo "tate=1" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(QUITAT 100)" "" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q 'TATE mode (Vertical games, screen turned right): the picture turned' $T/root/logs/boot.log && ! grep -q '\[border\] pacman ->' $T/root/logs/boot.log" "TATE mode turning the picture: no border"
nosan "$T"
# from the pause menu (Settings, Down x4 from Shader: Border, Right: Off -> Auto): the border at once, kept
bezel_root t50g 0 puckman=blue
P=$(PAUSE_SETTINGS 60 4 $RIGHT)
rc=$(run "$T" "0:0;$P;$(QUITAT 300)" "280" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '^border=1$' $T/root/fbneo-ps5.ini && grep -q '\[border\] pacman -> FBNeo/puckman.png (parent)' $T/root/logs/boot.log && $CHECK $T/dump/flip00280.ppm 100 540 0 0 255 8 >/dev/null" "the pause menu's Settings: Border Auto, shown and kept"
nosan "$T"
# Settings (Triangle on the shelf), Up x9 from Shader: Download all borders, Cross: the bezels of the games shown go to
# borders/wanted.txt, those already there left out (pacman's); with border_download=0, nothing
ALLBORDERS="0:0;20:$TRIANGLE;22:0;30:$UP;32:0;36:$UP;38:0;42:$UP;44:0;48:$UP;50:0;54:$UP;56:0;60:$UP;62:0;66:$UP;68:0;72:$UP;74:0;78:$UP;80:0;90:$CROSS;92:0;110:$CIRCLE;112:0;$(SHELFQUIT_AT 130)"
bezel_root t50h 1 pacman=green
addset ponpoko "$T/root/roms"
cp "$SETS/mslug/mslug.zip" "$T/root/roms/"
rc=$(run "$T" "$ALLBORDERS" "100")
W=$T/root/borders/wanted.txt
expect "[ $rc = 0 ] && grep -q 'the borders of the library asked for: 2 to download' $T/root/logs/boot.log && [ \"\$(cut -f1 $W | sort | tr '\n' ' ')\" = 'FBNeo/ponpoko.png FBNeo/puckman.png ' ]" "Download all borders: the missing bezels of the games shown (ponpoko, puckman) to borders/wanted.txt, not pacman's (there) or a hidden set's (mslug, incomplete)"
expect "grep -q '^FBNeo/ponpoko.png	https://raw.githubusercontent.com/thebezelproject/bezelproject-MAME/master/retroarch/overlay/ArcadeBezels/ponpoko.png$' $W" "  each with The Bezel Project's address"
nosan "$T"
bezel_root t50i 1
addset ponpoko "$T/root/roms"
echo "border_download=0" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "$ALLBORDERS" "100")
expect "[ $rc = 0 ] && grep -q 'but border_download=0: nothing downloaded' $T/root/logs/boot.log && [ ! -e $T/root/borders/wanted.txt ]" "border_download=0: Download all borders asks for nothing"
nosan "$T"
# border_download=0 after a Download all borders: the lists it left for the helper are emptied when the game list opens
bezel_root t50j 1
printf 'FBNeo/ponpoko.png\thttp://127.0.0.1:9/bz/ponpoko.png\n' >"$T/root/borders/wanted.txt"
printf 'FBNeo/pacman.png\thttp://127.0.0.1:9/bz/pacman.png\n' >"$T/root/borders/priority.txt"
echo "border_download=0" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(SHELFQUIT_AT 40)" "")
expect "[ $rc = 0 ] && [ -e $T/root/borders/wanted.txt ] && [ ! -s $T/root/borders/wanted.txt ] && [ ! -s $T/root/borders/priority.txt ] && grep -q 'the helper.s border lists emptied' $T/root/logs/boot.log" "border_download=0: the helper's border lists left by an earlier Download all borders are emptied"
nosan "$T"
# the border fitted to the driver's own screen before the first frame (Pac-Man: 288 lines upright): with Integer scale,
# nothing refitted on the game's thread when the first frame comes; a message box over the art (Controller 1: Player 2)
# darkens it, not to black
bezel_root t50k 1 puckman=blue
printf 'scale=1\ncontroller_1=2\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "0:0;$(QUITAT 100)" "60" "$T/root/roms/pacman.zip")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[border\] pacman -> FBNeo/puckman.png (parent): .* 288 lines' $B && ! grep -q 'refitted' $B" "Integer scale: the border fitted to Pac-Man's 288 lines at once, no refit at the first frame"
expect "$CHECK $T/dump/flip00060.ppm 50 1000 0 0 127 12 >/dev/null && $CHECK $T/dump/flip00060.ppm 50 900 0 0 255 8 >/dev/null" "  the message box over the border: the art darkened (not black), the art around it as it is"
nosan "$T"
fi

TATE_PAC52="--put pacman.6e=tests/data/tate-test.6e --put 82s123.7f=tests/data/tate-test.7f --put 82s126.4a=tests/data/tate-test.4a --put pacman.5e= --put pacman.5f="
TATE_PON52="--put ppokoj1.bin=tests/data/tate-test.6e --put 82s123.7f=tests/data/tate-test.7f --put 82s126.4a=tests/data/tate-test.4a --put ppoko9.bin= --put ppoko10.bin="
if want 52; then
echo "== 52. the menus turned with a TATE picture (2.7, fbneo-ps5#10): the pause menu and its pages, Triangle, menu_tate"
# the pause menu (15 rows, Resume selected): upright it is 1180 x 840 at 370,120, Resume's bar at y 224-270; turned it is
# drawn on a 1080 x 1920 canvas (1040 x 840 at 20,540, Resume's bar at y 644-690) and turned with the picture
# (the sets of group 48's test program: red, a blue band along the top of the upright screen)
for g in pacman ponpoko; do
	if [ ! -d "$SETS/tate-$g" ]; then
		mkdir -p "$SETS/tate-$g"
		case $g in pacman) P=$TATE_PAC52 ;; *) P=$TATE_PON52 ;; esac
		ASAN_OPTIONS=detect_leaks=0 $FAKE $g "$SETS/tate-$g" $P >/dev/null 2>&1 || echo "  (could not make the set tate-$g)"
	fi
done
P52="0:0;60:$L3R3;62:0" # (Circle at 100 leaves the pause menu: QUITAT opens it again)
P52C="100:$CIRCLE;102:0"
# a. vertical games, screen turned right (a quarter turn counter-clockwise): the canvas's top on the left, its left edge
#    at the bottom; Triangle: upright, kept in fbneo-ps5.ini; Triangle again: turned again
T=$(newroot t52a)
cp "$SETS/tate-pacman/"*.zip "$T/root/roms/"
echo "tate=1" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "$P52;90:$TRIANGLE;92:0;120:$TRIANGLE;122:0;150:$TRIANGLE;152:0;180:$CIRCLE;182:0;$(QUITAT 200)" "85,110,140,170" "$T/root/roms/pacman.zip")
D=$T/dump
expect "[ $rc = 0 ] && $CHECK $D/flip00085.ppm 667 540 78 62 170 >/dev/null && $CHECK $D/flip00085.ppm 960 1040 26 24 48 >/dev/null && ! $CHECK $D/flip00085.ppm 960 247 78 62 170 >/dev/null" "screen turned right: the pause menu turned with the picture (Resume's bar across the left, the box down to the bottom)"
expect "$CHECK $D/flip00110.ppm 960 247 78 62 170 >/dev/null && $CHECK $D/flip00110.ppm 450 540 26 24 48 >/dev/null && ! $CHECK $D/flip00110.ppm 667 540 78 62 170 >/dev/null" "  Triangle: upright, as before 2.7"
expect "$CHECK $D/flip00140.ppm 667 540 78 62 170 >/dev/null && $CHECK $D/flip00170.ppm 960 247 78 62 170 >/dev/null" "  Triangle again: turned, and upright once more"
expect "grep -q '^menu_tate=0$' $T/root/fbneo-ps5.ini && [ \$(grep -c '\[menu\] the menus over a TATE picture:' $T/root/logs/boot.log) = 3 ]" "  the choice kept in fbneo-ps5.ini (menu_tate)"
nosan "$T"
# b. screen turned left: the canvas turned clockwise (its top on the right)
T=$(newroot t52b)
cp "$SETS/tate-pacman/"*.zip "$T/root/roms/"
echo "tate=2" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "$P52;$P52C;$(QUITAT 120)" "85" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && $CHECK $T/dump/flip00085.ppm 1252 540 78 62 170 >/dev/null && $CHECK $T/dump/flip00085.ppm 960 40 26 24 48 >/dev/null" "screen turned left: the pause menu turned clockwise (Resume's bar across the right)"
nosan "$T"
# c. menu_tate=0 in fbneo-ps5.ini: upright with TATE on; a horizontal game in "vertical games" mode isn't turned: no
#    turning, and Triangle changes nothing
T=$(newroot t52c)
cp "$SETS/tate-pacman/"*.zip "$T/root/roms/"
printf 'tate=1\nmenu_tate=0\n' >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "$P52;$P52C;$(QUITAT 120)" "85" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && $CHECK $T/dump/flip00085.ppm 960 247 78 62 170 >/dev/null" "menu_tate=0: the menus upright with TATE on"
nosan "$T"
T=$(newroot t52d)
cp "$SETS/tate-ponpoko/"*.zip "$T/root/roms/"
echo "tate=1" >>"$T/root/fbneo-ps5.ini"
rc=$(run "$T" "$P52;90:$TRIANGLE;92:0;$P52C;$(QUITAT 120)" "85" "$T/root/roms/ponpoko.zip")
expect "[ $rc = 0 ] && $CHECK $T/dump/flip00085.ppm 960 247 78 62 170 >/dev/null && grep -q '^menu_tate=1$' $T/root/fbneo-ps5.ini && ! grep -q 'the menus over a TATE picture' $T/root/logs/boot.log" "a horizontal game, TATE for the vertical ones: upright, Triangle changes nothing"
nosan "$T"
# d. the pause menu's Settings turned too: 28 rows on the canvas (1040 x 1438 at 20,241), Shader's bar at y 391-437
T=$(newroot t52e)
cp "$SETS/tate-pacman/"*.zip "$T/root/roms/"
echo "tate=1" >>"$T/root/fbneo-ps5.ini"
P=$(PAUSE_SETTINGS 60 3 0)
DT=$(echo "$P" | tr ';' '\n' | grep -c ":$DOWN\$")
FT=$(( $(echo "$P" | tr ';' '\n' | grep ":$DOWN\$" | tail -1 | cut -d: -f1) + 4 ))
rc=$(run "$T" "0:0;$P;$(QUITAT 300)" "$FT" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && $CHECK $T/dump/flip$(printf %05d $FT).ppm 552 1035 78 62 170 >/dev/null && $CHECK $T/dump/flip$(printf %05d $FT).ppm 400 1035 26 24 48 >/dev/null" "the Settings page turned with the picture (TATE mode's row selected, its note below)"
nosan "$T"
fi

if want 53; then
echo "== 53. cheats (2.7, fbneo-ps5#11): FBNeo's cheat files (the game's .ini, MAME's .xml and cheat.dat), the pause menu's Cheats, kept per game"
H53=$WORK/h53 && rm -rf "$H53" && mkdir -p "$H53/cheats" "$H53/xml"
cat >"$H53/cheats/pacman.ini" <<'EOF'
// two cheats in FBNeo's own format
cheat "Write 99"
default 0
0 "Disabled"
1 "Enabled", 0, 0x4c10, 0x99

cheat "Lives"
default 0
0 "Disabled"
1 "Three", 0, 0x4c11, 0x03
2 "Nine", 0, 0x4c11, 0x09
EOF
cat >"$H53/xml/pacman.xml" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<mamecheat version="1">
  <cheat desc="Infinite Lives">
    <comment>Sets the lives counter every frame</comment>
    <script state="run">
      <action>maincpu.pb@4C12=05</action>
    </script>
  </cheat>
  <cheat desc="Select Level">
    <parameter min="1" max="3" step="1"/>
    <script state="run">
      <action>maincpu.pb@4C13=param</action>
    </script>
  </cheat>
  <cheat desc="A line of text"/>
</mamecheat>
EOF
printf ':pacman:00000000:4C14:00000042:000000FF:Set 42 at 4C14\n' >"$H53/xml/cheat.dat"
c53() { ASAN_OPTIONS=detect_leaks=0 TMPDIR=$H53 FBNEO_HEADLESS_CHEATS=$1 "$HEADLESS" cheats "$SETS/pacman" pacman "${@:2}" 2>>"$H53/err.txt"; }
# a. FBNeo's .ini: listed (the file's heading first), off until switched on; on: the bytes written every frame
o=$(c53 "$H53/cheats" --peek 4c10 --peek 4c11 | tr '\n' ';')
expect "[ '$o' = 'cheat 0 [ Cheats \"pacman.ini\" ] | - | ;cheat 1 Write 99 | Disabled | Disabled,Enabled;cheat 2 Lives | Disabled | Disabled,Three,Nine;peek 4c10 00;peek 4c11 00;' ]" "pacman.ini: a heading and two cheats, off, none used, the guard's mark gone once read ($o)"
o=$(c53 "$H53/cheats" 1=1 2=2 --peek 4c10 --peek 4c11 | tr '\n' ';')
expect "echo '$o' | grep -q 'set 1 1 ok;set 2 2 ok;.*cheat 2 Lives | Nine |.*peek 4c10 99;peek 4c11 09;cheats used;' && [ \"\$(cat $H53/fbneo-headless/pacman.cheats)\" = \"\$(printf 'Write 99\tEnabled\nLives\tNine')\" ]" "switched on: 0x99 and Nine written into the game's RAM, kept in config/pacman.cheats"
o=$(c53 "$H53/cheats" --peek 4c10 --peek 4c11 | tr '\n' ';')
expect "echo '$o' | grep -q '^mark kept;.*cheat 1 Write 99 | Enabled |.*cheat 2 Lives | Nine |.*peek 4c10 99;peek 4c11 09;cheats used;' && grep -q '2 switched on (config/pacman.cheats)' $H53/err.txt" "the next start: both switched on again from config/pacman.cheats (used: no netplay in this game; the guard's mark kept for the first frames)"
c53 "$H53/cheats" 1=0 >/dev/null; o=$(cat "$H53/fbneo-headless/pacman.cheats"); c53 "$H53/cheats" 2=0 >/dev/null
expect "[ \"\$o\" = \"\$(printf 'Lives\tNine')\" ] && [ ! -e $H53/fbneo-headless/pacman.cheats ]" "switched off: dropped from the file, which goes when none is on"
# b. MAME's formats: cheat.dat's line, the .xml's scripts (a parameter's values, a comment, a line of text)
o=$(c53 "$H53/xml" 1=1 3=1 4=2 --peek 4c12 --peek 4c13 --peek 4c14 | tr '\n' ';')
expect "echo '$o' | grep -q 'cheat 1 Set 42 at 4C14 | Set 42 at 4C14 |.*cheat 3 Infinite Lives | Enabled | Disabled,Enabled;cheat 4 Select Level | 2 | Disabled,1,2,3;cheat 5 A line of text | - | ;peek 4c12 05;peek 4c13 02;peek 4c14 42;'" "MAME's cheat.dat and .xml (scripts, a parameter, a heading): read and run ($o)"
rm -f "$H53/fbneo-headless/pacman.cheats"
# c. no cheat folder (FBNEO_HEADLESS_CHEATS unset): none read, none can be switched on
o=$(ASAN_OPTIONS=detect_leaks=0 TMPDIR=$H53 "$HEADLESS" cheats "$SETS/pacman" pacman 1=1 2>/dev/null | tr '\n' ';')
expect "[ '$o' = 'set 1 1 FAILED;' ]" "without the cheats folder: nothing read"
expect "! grep -q 'AddressSanitizer\|runtime error' $H53/err.txt" "no sanitizer reports"
# c2. options from 1 (no option 0): given a "Disabled" one, switched on and off (no crash); "default 1": off is off
mkdir -p "$H53/odd"
cat >"$H53/odd/pacman.ini" <<'EOF'
cheat "From one"
1 "On", 0, 0x4c16, 0x16

cheat "Default one"
default 1
0 "Off"
1 "On", 0, 0x4c17, 0x17
EOF
o=$(c53 "$H53/odd" 1=1 2=1 --peek 4c16 --peek 4c17 | tr '\n' ';')
o2=$(c53 "$H53/odd" 1=0 2=0 | tr '\n' ';')
expect "echo '$o' | grep -q 'cheat 1 From one | On | Disabled,On;cheat 2 Default one | On | Off,On;peek 4c16 16;peek 4c17 17;' && echo '$o2' | grep -q 'set 1 0 ok;set 2 0 ok;.*cheat 1 From one | Disabled |.*cheat 2 Default one | Off |' && [ ! -e $H53/fbneo-headless/pacman.cheats ]" "a cheat without option 0 (one made: Disabled) and one whose default is 1: both on, then off"
# c3. damaged files the loader takes in its stride: a negative option, CPU 9, a file that includes itself twice (16
#     includes at most: 17 copies, cheat.dat's one more), cheat.dat lines
#     with too many colons, too few, a linked line with no cheat before it, a name of 300 characters
mkdir -p "$H53/bad"
long=$(printf 'x%.0s' $(seq 1 300))
cat >"$H53/bad/pacman.ini" <<EOF
include "pacman"
include "pacman"
cheat "$long"
0 "Disabled"
-100000 "Negative", 0, 0x4c18, 0x18
1 "CPU nine", 9, 0x4c18, 0x18
2 "Fine", 0, 0x4c18, 0x18
EOF
{
	printf ':pacman:00008000:4C19:00000001:000000FF:linked, with no cheat before\n'
	printf ':pacman:00000000:4C19:00000019:000000FF:%s\n' "$long"
	printf ':pacman:0:1:2:3:4:5:6:7:8:9:10:11:12:13:14:15:16:17:18:19:20\n'
	printf ':pacman:0:1\n'
} >"$H53/bad/cheat.dat"
o=$(c53 "$H53/bad" | tr '\n' ';')
cut=$(printf 'x%.0s' $(seq 1 255))
expect "echo '$o' | grep -q 'cheat [0-9]* $cut | Disabled |' && ! echo '$o' | grep -q Negative && [ \$(echo '$o' | grep -o 'cheat [0-9]* $cut ' | wc -l) -le 18 ] && ! grep -q 'AddressSanitizer\|runtime error' $H53/err.txt" "damaged files (negative option, CPU 9, two includes of itself, odd cheat.dat lines, a 300-character name): read safely, the name cut"
rm -f "$H53/fbneo-headless/pacman.cheats"
# c4. a file the loader would stop the app on (FBNEO_HOST_CHEATS_STOP stands for it): the next start leaves the same
#     files unread and says so; changed, they are read again
mkdir -p "$H53/stop" && cp "$H53/cheats/pacman.ini" "$H53/stop/"
ASAN_OPTIONS=detect_leaks=0 TMPDIR=$H53 FBNEO_HEADLESS_CHEATS=$H53/stop FBNEO_HOST_CHEATS_STOP=1 "$HEADLESS" cheats "$SETS/pacman" pacman >/dev/null 2>&1; rcs=$?
o=$(c53 "$H53/stop" | tr '\n' ';')
echo "// changed" >>"$H53/stop/pacman.ini"
o2=$(c53 "$H53/stop" | tr '\n' ';')
expect "[ $rcs = 3 ] && [ '$o' = 'mark kept;cheat files not read;' ] && grep -q 'not read: the app stopped while it read or ran these cheat files last time' $H53/err.txt && echo '$o2' | grep -q 'cheat 1 Write 99' && [ ! -e $H53/fbneo-headless/pacman.cheats-reading ]" "the app stopped while reading: the same files left unread at the next start, read again once changed"
# c5. a one-shot cheat (cheat.dat's flag 1) isn't kept; Nebula's <set>.dat isn't read on the PS5
mkdir -p "$H53/once"
printf ':pacman:00000001:4C1A:0000001A:000000FF:Once' >"$H53/once/cheat.dat" # (no newline at its end)
printf 'Name=Nebula\n0=Off\n1=On,4c1b,1b\n' >"$H53/once/pacman.dat"
o=$(c53 "$H53/once" 1=1 --peek 4c1a | tr '\n' ';')
expect "echo '$o' | grep -q 'set 1 1 ok;.*peek 4c1a 1a;' && ! echo '$o' | grep -q Nebula && [ ! -e $H53/fbneo-headless/pacman.cheats ]" "a one-shot cheat (cheat.dat's last line, no newline): applied, not kept; no Nebula file read"
rm -f "$H53/once/cheat.dat" "$H53/once/pacman.dat"
cat >"$H53/once/pacman.xml" <<'EOF'
<mamecheat version="1">
  <cheat desc="Set once">
    <script state="on"><action>maincpu.pb@4C1D=1D</action></script>
  </cheat>
</mamecheat>
EOF
o=$(c53 "$H53/once" 1=1 --peek 4c1d | tr '\n' ';')
expect "echo '$o' | grep -q 'cheat 1 Set once | Disabled | Disabled,Set;peek 4c1d 1d;' && echo '$o' | grep -q '^set 1 1 ok;' && [ ! -e $H53/fbneo-headless/pacman.cheats ]" "a MAME one-shot (Set): run, off by itself, not kept"
# c6. netplay's "all off": a MAME cheat's off script runs at once (not in the next frame, on one console only)
mkdir -p "$H53/net"
cat >"$H53/net/pacman.xml" <<'EOF'
<mamecheat version="1">
  <cheat desc="On Off">
    <script state="on"><action>maincpu.pb@4C1C=11</action></script>
    <script state="run"><action>maincpu.pb@4C1C=22</action></script>
    <script state="off"><action>maincpu.pb@4C1C=77</action></script>
  </cheat>
</mamecheat>
EOF
o=$(c53 "$H53/net" 1=1 --off --peek 4c1c | tr '\n' ';')
expect "echo '$o' | grep -q 'cheat 1 On Off | Disabled |.*peek 4c1c 77;' && [ \"\$(cat $H53/fbneo-headless/pacman.cheats)\" = \"\$(printf 'On Off\tEnabled')\" ]" "netplay's all off: the off script run at once, the cheat off; the game's saved choice kept"
rm -f "$H53/fbneo-headless/pacman.cheats"
expect "! grep -q 'AddressSanitizer\|runtime error' $H53/err.txt" "  no sanitizer reports"
# d. in the app: the pause menu's Cheats (after Settings: Down x10), Right on the first cheat (Infinite Lives, the .xml's:
#    cheat.dat, the .xml, then the game's .ini), Down, Right twice (Select Level 2), kept; the next start switches them on
T=$(newroot t53)
cp "$SETS/pacman/"*.zip "$T/root/roms/"
mkdir -p "$T/root/cheats" && cp "$H53/cheats/pacman.ini" "$H53/xml/pacman.xml" "$T/root/cheats/"
P="0:0;60:$L3R3;62:0"; t=70
for i in $(seq 1 10); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$CROSS;$((t + 2)):0;$((t + 12)):$RIGHT;$((t + 14)):0;$((t + 20)):$DOWN;$((t + 22)):0;$((t + 28)):$RIGHT;$((t + 30)):0"
P="$P;$((t + 36)):$RIGHT;$((t + 38)):0"; D53=$((t + 44)); P="$P;$((t + 50)):$CIRCLE;$((t + 52)):0"; D53b=$((t + 60))
rc=$(run "$T" "$P;$((t + 70)):$CIRCLE;$((t + 72)):0;$(QUITAT $((t + 100)))" "$D53,$D53b" "$T/root/roms/pacman.zip")
B=$T/root/logs/boot.log
expect "[ $rc = 0 ] && grep -q '\[cheats\] pacman: 4 cheat(s) in .*/cheats/, 0 switched on' $B && grep -q '\[cheats\] pacman: \"Infinite Lives\" Enabled' $B && grep -q '\[cheats\] pacman: \"Select Level\" 2' $B" "the Cheats page: Infinite Lives on, Select Level 2"
expect "[ \"\$(cat $T/root/config/pacman.cheats)\" = \"\$(printf 'Infinite Lives\tEnabled\nSelect Level\t2')\" ]" "  kept in /data/fbneo/config/pacman.cheats"
# the page: 8 rows (the .xml's heading, its three entries, the .ini's heading and two cheats, Back): 1180 x 518 at
# 370,281, Select Level's bar (its third row) at y 477-523; the pause menu again, Cheats selected (its eleventh row:
# y 684-730), "2 on"
expect "$CHECK $T/dump/flip$(printf %05d $D53).ppm 960 500 78 62 170 >/dev/null && $CHECK $T/dump/flip$(printf %05d $D53b).ppm 960 707 78 62 170 >/dev/null" "  the page and the pause menu's row (Cheats selected)"
nosan "$T"
# (and Netplay, Host a game: refused, a cheat being on: Down x8 to Netplay, Down x3 to Host)
P="0:0;60:$L3R3;62:0"; t=70
for i in $(seq 1 8); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$CROSS;$((t + 2)):0"; t=$((t + 12))
for i in $(seq 1 3); do P="$P;$t:$DOWN;$((t + 2)):0"; t=$((t + 6)); done
P="$P;$t:$CROSS;$((t + 2)):0;$((t + 20)):$CIRCLE;$((t + 22)):0;$((t + 30)):$CIRCLE;$((t + 32)):0"
rc=$(run "$T" "$P;$(QUITAT $((t + 60)))" "" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && grep -q '\[cheats\] pacman: 4 cheat(s) in .*, 2 switched on (config/pacman.cheats)' $T/root/logs/boot.log" "the next start: both switched on again"
expect "grep -q '\[netplay\] not started: a cheat was switched on in this game' $T/root/logs/boot.log && ! grep -q '\[netplay\] hosting' $T/root/logs/boot.log" "  netplay refused (a cheat may have patched the game's ROM): the game must start without cheats"
nosan "$T"
# (the guard's mark while the kept cheats first run: the app stopped then (the flip limit stands for it) keeps it; the
# pause menu opened then ends the watch (no cheat runs there, and the app may be closed from the home screen))
rc=$(MAXFLIPS=60 run "$T" "0:0" "" "$T/root/roms/pacman.zip")
expect "[ $rc = 3 ] && [ -e $T/root/config/pacman.cheats-reading ]" "the app stopped in the game's first frames with the kept cheats: the guard's mark stays"
rm -f "$T/root/config/pacman.cheats-reading"
rc=$(MAXFLIPS=90 run "$T" "0:0;30:$L3R3;32:0" "" "$T/root/roms/pacman.zip")
expect "[ $rc = 3 ] && [ ! -e $T/root/config/pacman.cheats-reading ] && grep -q '2 switched on (config/pacman.cheats)' $T/root/logs/boot.log" "  the pause menu opened then, the app stopped there: the mark gone (the files not blamed)"
# e. the folder made at the start, for the files to go in; a game with none says nothing about cheats
T=$(newroot t53b)
cp "$SETS/pacman/"*.zip "$T/root/roms/"
rc=$(run "$T" "0:0;$(QUITAT 60)" "" "$T/root/roms/pacman.zip")
expect "[ $rc = 0 ] && [ -d $T/root/cheats ] && ! grep -q '\[cheats\]' $T/root/logs/boot.log" "the cheats folder made at the start (/data/fbneo/cheats); no cheat file: nothing logged"
nosan "$T"
fi

echo
echo "passed $PASS, failed $FAIL  (work dir $WORK)"
[ $FAIL = 0 ]
