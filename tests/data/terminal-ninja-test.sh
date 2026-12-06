#!/bin/sh
# terminal.ninja terminal test
#
# Draws one line per feature, with what you should see beside it: 24-bit
# colour, text styles, every underline style, ligatures, Nerd Font icons,
# emoji, CJK width, box drawing, hyperlinks and inline images. Then compare
# with how other terminals did at
# https://terminal.ninja/tools/terminal-feature-support/ (macOS) or
# https://terminal.ninja/tools/linux-terminal-feature-support/
#
# What each row means, and what to do about a failure:
# https://terminal.ninja/tools/terminal-test/
#
#     curl -sSf https://terminal.ninja/terminal-test.sh | sh
#
# Plain POSIX sh, nothing to install. It asks the terminal its name and
# version (XTVERSION), and otherwise only prints.
#
# MIT licence. https://terminal.ninja

# The matrix for this platform; both pages have the same rows and anchors.
case $(uname -s 2>/dev/null) in
  Linux) MATRIX=https://terminal.ninja/tools/linux-terminal-feature-support/ ;;
  *) MATRIX=https://terminal.ninja/tools/terminal-feature-support/ ;;
esac

ESC=$(printf '\033')
ST="$ESC\\"
RESET="$ESC[0m"
BOLD="$ESC[1m"
DIM="$ESC[2m"

# Ask the terminal who it is. XTVERSION goes first and DA1 second: every
# terminal answers DA1, and answers in order, so once the DA1 reply arrives
# there is nothing more to wait for. Reads /dev/tty rather than stdin, which
# is the script itself under `curl | sh`.
xtversion() {
  saved=$(stty -g </dev/tty 2>/dev/null) || return 0
  trap 'stty "$saved" </dev/tty; printf "%s" "$RESET"; exit 130' INT TERM
  stty -echo -icanon min 0 time 3 </dev/tty
  printf '%s[>q%s[c' "$ESC" "$ESC" >/dev/tty
  reply=
  tries=0
  while [ "$tries" -lt 20 ]; do
    chunk=$(dd bs=256 count=1 </dev/tty 2>/dev/null)
    [ -z "$chunk" ] && break
    reply=$reply$chunk
    case $reply in *"$ESC[?"*c) break ;; esac
    tries=$((tries + 1))
  done
  stty "$saved" </dev/tty
  trap - INT TERM
  case $reply in
    *"${ESC}P>|"*)
      reply=${reply#*"${ESC}P>|"}
      printf '%s' "${reply%%"$ESC"*}"
      ;;
  esac
}

cols=$(stty size 2>/dev/null </dev/tty | cut -d' ' -f2)
[ -n "$cols" ] || cols=$(tput cols 2>/dev/null) || cols=80

# Each label links to its row in the matrix, in terminals that do hyperlinks.
label() {
  printf '  %s]8;;%s#%s%s%s%s]8;;%s%s[15G' \
    "$ESC" "$MATRIX" "$2" "$ST" "$1" "$ESC" "$ST" "$ESC"
}

# What to look for, in column 52. Moving there with a cursor sequence rather
# than padding means emoji and CJK widths can't push it out of line. Narrower
# than 80 columns, it goes on the line below instead.
hint() {
  if [ "$cols" -ge 80 ]; then
    printf '%s[52G%s%s%s\n' "$ESC" "$DIM" "$1" "$RESET"
  else
    printf '\n%14s%s%s%s\n' '' "$DIM" "$1" "$RESET"
  fi
}

# 32-cell colour ramps: red in 24-bit, the same red snapped to the 256-colour
# cube (what a terminal that quantises 24-bit colour would show), and a
# rainbow.
ramp() {
  awk -v kind="$1" -v esc="$ESC" 'BEGIN {
    n = 32
    for (i = 0; i < n; i++) {
      if (kind == "red") {
        printf "%s[48;2;%d;0;0m ", esc, int(i * 255 / (n - 1) + 0.5)
      } else if (kind == "256") {
        printf "%s[48;5;%dm ", esc, 16 + 36 * int(i * 5 / (n - 1) + 0.5)
      } else {
        h = i * 6 / n; s = int(h); f = h - s
        hi = 230; lo = 46; up = lo + (hi - lo) * f; dn = hi - (hi - lo) * f
        if (s == 0) { r = hi; g = up; b = lo }
        else if (s == 1) { r = dn; g = hi; b = lo }
        else if (s == 2) { r = lo; g = hi; b = up }
        else if (s == 3) { r = lo; g = dn; b = hi }
        else if (s == 4) { r = up; g = lo; b = hi }
        else { r = hi; g = lo; b = dn }
        printf "%s[48;2;%d;%d;%dm ", esc, r, g, b
      }
    }
  }'
  printf '%s' "$RESET"
}

underlines() {
  for style in 1:single 2:double 3:curly 4:dotted 5:dashed; do
    printf '%s[4:%sm%s%s%s ' "$ESC" "${style%%:*}" "$1" "${style#*:}" "$RESET"
  done
}

# A 60x18-pixel red rectangle: colour register 1 set to red, then three bands of
# six pixel rows ("~" is all six on, "!60" repeats it).
sixel() {
  printf '%sPq"1;1;60;18#1;2;100;0;0#1!60~-!60~-!60~%s' "$ESC" "$ST"
}

# An 8x8 green image scaled to 6x1 cells, as in the matrix's test pattern. q=2
# stops the terminal replying, C=1 leaves the cursor where it was.
kitty() {
  printf '%s_Ga=T,f=24,s=8,v=8,c=6,r=1,C=1,q=2;AMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgAAMgA%s' "$ESC" "$ST"
}

# Images go in from a saved cursor position, after label()'s cursor move: WezTerm clips
# a sixel by however many characters were printed just before it.
image() {
  printf '%s7' "$ESC"
  "$1"
  printf '%s8' "$ESC"
}

if [ -t 1 ]; then
  who=$(xtversion)
fi
if [ -z "$who" ]; then
  if [ -n "$TERM_PROGRAM" ]; then
    who="$TERM_PROGRAM${TERM_PROGRAM_VERSION:+ $TERM_PROGRAM_VERSION} (from \$TERM_PROGRAM)"
  else
    who="didn't say"
  fi
fi

ZWJ=$(printf '\342\200\215')

printf '\n  %sterminal.ninja terminal test%s\n' "$BOLD" "$RESET"
printf '  Terminal: %s\n' "$who"
printf '  %sTERM=%s  COLORTERM=%s%s\n' "$DIM" "${TERM:-unset}" "${COLORTERM:-unset}" "$RESET"
if [ -n "$TMUX" ]; then mux=tmux
elif [ -n "$ZELLIJ" ]; then mux=Zellij
elif [ -n "$STY" ]; then mux=screen
fi
if [ -n "$mux" ]; then
  printf '  Inside %s: this shows what %s passes through, not your terminal alone.\n' "$mux" "$mux"
fi
echo

label 24-bit truecolor; ramp red; hint "smooth, no bands"
label 256 truecolor; ramp 256; hint "six bands, for comparison"
label rainbow truecolor; ramp rainbow; hint "smooth, no bands"
label contrast named-colours
printf '%s[31;41m▀▀▀%s[34;44m▀▀▀%s %s[38;5;1;48;5;1m▀▀▀%s[38;5;4;48;5;4m▀▀▀%s' \
  "$ESC" "$ESC" "$RESET" "$ESC" "$ESC" "$RESET"
hint "two identical red-blue bars"
echo

label styles italic
printf '%s[2mdim%s %s[3mitalic%s %s[1;3mbold-italic%s' \
  "$ESC" "$RESET" "$ESC" "$RESET" "$ESC" "$RESET"
hint "fainter, slanted, both"
label "" strikethrough
printf '%s[9mstrike%s %s[53moverline%s' "$ESC" "$RESET" "$ESC" "$RESET"
hint "line through, line above"
label underline underline-single; underlines ""; hint "each line as named"
label coloured underline-colour; underlines "$ESC[58:2::255:0:0m"; hint "red lines, normal text"
echo

label ligatures ligatures; printf '%s' '->  =>  !=  ===  <=  >=  ::'; hint "joined, if the font has them"
label "nerd font" nerd-font
printf '\356\202\240  \356\202\260  \357\202\233  \356\234\274  \356\236\250  \357\205\271'
hint "six icons, not boxes"
label emoji emoji
printf '|👍|👍🏽|🇬🇧|👨%s👩%s👧|' "$ZWJ" "$ZWJ"
hint "four glyphs, bars on ruler"
label "" emoji; printf '|..|..|..|..|\n'
label CJK cjk-width; printf '|日本|語|'; hint "bars on the ruler"
label "" cjk-width; printf '|....|..|\n'
label boxes box-drawing; printf '╭──╮ ▁▂▃▄▅▆▇█ ░▒▓'; hint "joined box, smooth steps"
label "" box-drawing; printf '╰──╯\n'
echo

# Make sure the rows below are on screen before drawing images into them, so
# nothing scrolls the screen out from under a saved cursor position: not an
# image, nor one printed as text by a terminal without images, which wraps
# over the next three rows.
printf '\n\n\n\n\n\n\n\n%s[8A' "$ESC"
label hyperlink hyperlinks
printf '%s]8;;%s%sthe feature matrix%s]8;;%s' "$ESC" "$MATRIX" "$ST" "$ESC" "$ST"
hint "hover, then Cmd/Ctrl-click"
label sixel sixel; image sixel; hint "a red rectangle"
label kitty kitty-graphics; image kitty; hint "a green rectangle"
# A terminal without images may print one as text, wrapping onto the next
# line; clear the overflow.
printf '%s[J\n' "$ESC"

link() {
  printf '  %s]8;;%s%s%s%s]8;;%s\n' "$ESC" "$1" "$ST" "$1" "$ESC" "$ST"
}
printf '  How other terminals did, row by row:\n'
link "$MATRIX"
printf '  What each row means, and what to do about a failure:\n'
link https://terminal.ninja/tools/terminal-test/
echo
