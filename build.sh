#!/usr/bin/env bash
# ==============================================================================
# RealRTCW — Sofia Edition | Native Linux Build & Steam Staging Pipeline
# ==============================================================================
set -euo pipefail
shopt -s nullglob

# ------------------------------------------------------------------------------
# Configuration & Defaults
# ------------------------------------------------------------------------------
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_DIR="${REALRTCW_INSTALL_DIR:-/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/RealRTCW}"
DISTROBOX_NAME="${REALRTCW_DISTROBOX:-fedora}"
STEAM_API_SRC="${REALRTCW_STEAM_API_SRC:-/var/mnt/nvme-game-1/SteamLibrary/steamapps/common/DayZServer/libsteam_api.so}"
MIMALLOC_VERSION="v3.7.2"

INSIDE_CONTAINER=0
PORTABLE="${REALRTCW_PORTABLE:-0}"
USE_CLANG="${REALRTCW_CLANG:-0}"
VERBOSE="${REALRTCW_VERBOSE:-0}"
RUN_TESTS=0
RUN_SANITIZERS=0
CLEAN_BUILD=0
GEN_COMPILE_DB=0
RUN_TIDY=0
CHECK_FORMAT=0
NO_STAGE=0
USE_PGO="${REALRTCW_PGO:-1}"
PGO_EXPLICIT=0
PGO_PHASE=""
PGO_DURATION="${REALRTCW_PGO_DURATION:-60}"
PGO_MAP="${REALRTCW_PGO_MAP:-escape1}"
PGO_DIR="${SCRIPT_DIR}/.deps/pgo-data"
ERR_LOG_DEST="${SCRIPT_DIR}/.deps/last-error.log"

FORWARD_ARGS=()
PASS1_ARGS=()
PASS2_ARGS=()

# Runtime UI / cleanup state
ACTIVE_PID=""
TMP_DIR=""
SUPPRESS_ERR_TRAP=0
TIMINGS_FILE="${REALRTCW_TIMINGS_FILE:-}"
STEP_IDX=0
STEP_TOTAL=0

# ------------------------------------------------------------------------------
# Terminal Capabilities, Theme & Glyphs
# ------------------------------------------------------------------------------
USE_COLOR=0
USE_TRUECOLOR=0
IS_ANIM=0
USE_UTF8=0

if [[ -z "${NO_COLOR:-}" ]]; then
  if [[ -n "${FORCE_COLOR:-}" && "${FORCE_COLOR}" != "0" ]]; then
    USE_COLOR=1
  elif [[ -t 1 ]]; then
    USE_COLOR=1
  fi
fi

if [[ -t 1 && "${TERM:-dumb}" != "dumb" ]]; then
  IS_ANIM=1
fi

if [[ "${USE_COLOR}" -eq 1 ]]; then
  if [[ "${COLORTERM:-}" =~ (truecolor|24bit) ]]; then
    USE_TRUECOLOR=1
  fi
fi

if [[ "${LC_ALL:-${LC_CTYPE:-${LANG:-}}}" =~ [Uu][Tt][Ff]-?8 ]]; then
  USE_UTF8=1
fi

# Responsive box width (forwarded into container for matching frames)
TERM_COLS="${REALRTCW_COLS:-}"
if [[ -z "${TERM_COLS}" ]]; then
  TERM_COLS="$(tput cols 2>/dev/null || printf '80')"
fi
if ! [[ "${TERM_COLS}" =~ ^[0-9]+$ ]] || (( TERM_COLS < 56 )); then
  TERM_COLS=80
fi
BOX_WIDTH=$(( TERM_COLS - 2 ))
(( BOX_WIDTH > 86 )) && BOX_WIDTH=86
(( BOX_WIDTH < 62 )) && BOX_WIDTH=62
BOX_INNER=$(( BOX_WIDTH - 2 ))

# Theme palette (slate + ice-cyan + amber + emerald + coral)
if [[ "${USE_TRUECOLOR}" -eq 1 ]]; then
  C_RESET=$'\033[0m'
  C_BOLD=$'\033[1m'
  C_DIM=$'\033[2m'
  C_WHITE=$'\033[38;2;241;245;249m'
  C_MUTED=$'\033[38;2;148;163;184m'
  C_BORDER=$'\033[38;2;71;85;105m'
  C_ACCENT=$'\033[38;2;56;189;248m'
  C_CYAN=$'\033[38;2;34;211;238m'
  C_BLUE=$'\033[38;2;96;165;250m'
  C_GREEN=$'\033[38;2;52;211;153m'
  C_YELLOW=$'\033[38;2;251;191;36m'
  C_RED=$'\033[38;2;248;113;113m'
  C_PURPLE=$'\033[38;2;192;132;252m'
  # Subtle pill backgrounds
  BG_CYAN=$'\033[48;2;14;52;74m\033[38;2;125;211;252m'
  BG_GREEN=$'\033[48;2;6;58;46m\033[38;2;110;231;183m'
  BG_YELLOW=$'\033[48;2;68;44;10m\033[38;2;252;211;77m'
  BG_RED=$'\033[48;2;72;22;26m\033[38;2;252;165;165m'
  BG_PURPLE=$'\033[48;2;52;28;76m\033[38;2;216;180;254m'
  BG_SLATE=$'\033[48;2;30;41;59m\033[38;2;203;213;225m'
  # 24-step smooth gradient: sky (#38bdf8) -> cyan (#22d3ee) -> emerald (#34d399)
  GRADIENT_24=(
    $'\033[38;2;56;189;248m'  $'\033[38;2;53;191;247m'  $'\033[38;2;50;193;246m'
    $'\033[38;2;47;195;245m'  $'\033[38;2;44;197;244m'  $'\033[38;2;41;200;243m'
    $'\033[38;2;38;202;242m'  $'\033[38;2;36;205;240m'  $'\033[38;2;35;207;239m'
    $'\033[38;2;34;209;238m'  $'\033[38;2;34;211;236m'  $'\033[38;2;34;211;230m'
    $'\033[38;2;35;211;223m'  $'\033[38;2;37;211;215m'  $'\033[38;2;39;211;207m'
    $'\033[38;2;41;211;199m'  $'\033[38;2;43;211;191m'  $'\033[38;2;45;211;183m'
    $'\033[38;2;47;211;176m'  $'\033[38;2;49;211;169m'  $'\033[38;2;50;211;163m'
    $'\033[38;2;51;211;158m'  $'\033[38;2;52;211;155m'  $'\033[38;2;52;211;153m'
  )
elif [[ "${USE_COLOR}" -eq 1 ]]; then
  C_RESET=$'\033[0m'
  C_BOLD=$'\033[1m'
  C_DIM=$'\033[2m'
  C_WHITE=$'\033[97m'
  C_MUTED=$'\033[90m'
  C_BORDER=$'\033[90m'
  C_ACCENT=$'\033[96m'
  C_CYAN=$'\033[36m'
  C_BLUE=$'\033[94m'
  C_GREEN=$'\033[92m'
  C_YELLOW=$'\033[93m'
  C_RED=$'\033[91m'
  C_PURPLE=$'\033[95m'
  BG_CYAN=$'\033[1;36m'
  BG_GREEN=$'\033[1;32m'
  BG_YELLOW=$'\033[1;33m'
  BG_RED=$'\033[1;31m'
  BG_PURPLE=$'\033[1;35m'
  BG_SLATE=$'\033[1;37m'
  GRADIENT_24=()
else
  C_RESET="" C_BOLD="" C_DIM="" C_WHITE="" C_MUTED="" C_BORDER=""
  C_ACCENT="" C_CYAN="" C_BLUE="" C_GREEN="" C_YELLOW="" C_RED="" C_PURPLE=""
  BG_CYAN="" BG_GREEN="" BG_YELLOW="" BG_RED="" BG_PURPLE="" BG_SLATE=""
  GRADIENT_24=()
fi

# Single-width glyphs for exact column alignment
if [[ "${USE_UTF8}" -eq 1 ]]; then
  GL_TL="╭" GL_TR="╮" GL_BL="╰" GL_BR="╯"
  GL_ML="├" GL_MR="┤" GL_H="─" GL_V="│"
  GL_OK="✓" GL_ERR="✗" GL_WARN="!" GL_DOT="•" GL_ARROW="▸" GL_DIAMOND="◆"
  GL_BAR_FULL="━" GL_BAR_EMPTY="─" GL_ELLIP="…" GL_SEP="·"
  SPINNER_FRAMES=(⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏)
  FRAC_BLOCKS=("" "▏" "▎" "▍" "▌" "▋" "▊" "▉" "█")
else
  GL_TL="+" GL_TR="+" GL_BL="+" GL_BR="+"
  GL_ML="+" GL_MR="+" GL_H="-" GL_V="|"
  GL_OK="+" GL_ERR="x" GL_WARN="!" GL_DOT="*" GL_ARROW=">" GL_DIAMOND="*"
  GL_BAR_FULL="#" GL_BAR_EMPTY="-" GL_ELLIP="..." GL_SEP "|"
  SPINNER_FRAMES=("-" "\\" "|" "/")
  FRAC_BLOCKS=("" "." ":" "-" "=" "#" "#" "#" "#")
fi

# ------------------------------------------------------------------------------
# Pure-Bash Formatting, Box Drawing & Timing Helpers
# ------------------------------------------------------------------------------
_STRIPPED=""
_REP=""
_TRUNC=""
_BAR=""

strip_ansi() {
  local s="$1"
  local re=$'\033''\[[0-9;]*[[:alpha:]]'
  while [[ "${s}" =~ ${re} ]]; do
    local m="${BASH_REMATCH[0]}"
    s="${s//"${m}"/}"
  done
  _STRIPPED="${s}"
}

repeat_char() {
  local ch="$1" n="$2" out="" i
  (( n < 0 )) && n=0
  for ((i = 0; i < n; i++)); do
    out+="${ch}"
  done
  _REP="${out}"
}

middle_trunc() {
  local s="$1" max="$2"
  if (( ${#s} <= max )); then
    _TRUNC="${s}"
    return
  fi
  if (( max <= 5 )); then
    _TRUNC="${s:0:max}"
    return
  fi
  local elen="${#GL_ELLIP}"
  local keep=$(( (max - elen) / 2 ))
  local tail_len=$(( max - keep - elen ))
  _TRUNC="${s:0:keep}${GL_ELLIP}${s:${#s}-tail_len}"
}

repeat_char "${GL_H}" "${BOX_INNER}"
BOX_RULE="${_REP}"

box_top() {
  local left="${1:-}" right="${2:-}" color="${3:-${C_BORDER}}"
  if [[ -z "${left}" ]]; then
    printf "%s%s%s%s%s\n" "${color}" "${GL_TL}" "${BOX_RULE}" "${GL_TR}" "${C_RESET}"
    return
  fi
  strip_ansi "${left}"
  local llen="${#_STRIPPED}"
  if [[ -z "${right}" ]]; then
    local dashes=$(( BOX_INNER - llen - 3 ))
    (( dashes < 1 )) && dashes=1
    repeat_char "${GL_H}" "${dashes}"
    printf "%s%s%s %s%s %s%s%s%s\n" \
      "${color}" "${GL_TL}" "${GL_H}" \
      "${C_RESET}${left}${color}" "" "${_REP}" "${GL_TR}" "${C_RESET}"
    return
  fi
  strip_ansi "${right}"
  local rlen="${#_STRIPPED}"
  local dashes=$(( BOX_INNER - llen - rlen - 6 ))
  if (( dashes < 1 )); then
    box_top "${left}" "" "${color}"
    return
  fi
  repeat_char "${GL_H}" "${dashes}"
  printf "%s%s%s %s%s %s %s%s %s%s%s\n" \
    "${color}" "${GL_TL}" "${GL_H}" \
    "${C_RESET}${left}${color}" "" "${_REP}" \
    "${C_RESET}${right}${color}" "" "${GL_H}" "${GL_TR}" "${C_RESET}"
}

box_sep() {
  local color="${1:-${C_BORDER}}"
  printf "%s%s%s%s%s\n" "${color}" "${GL_ML}" "${BOX_RULE}" "${GL_MR}" "${C_RESET}"
}

box_bottom() {
  local color="${1:-${C_BORDER}}"
  printf "%s%s%s%s%s\n" "${color}" "${GL_BL}" "${BOX_RULE}" "${GL_BR}" "${C_RESET}"
}

box_row() {
  local content="${1:-}" color="${2:-${C_BORDER}}"
  strip_ansi "${content}"
  local vlen="${#_STRIPPED}"
  local pad=$(( BOX_INNER - vlen ))
  (( pad < 0 )) && pad=0
  printf "%s%s%s%s%*s%s%s%s\n" \
    "${color}" "${GL_V}" "${C_RESET}" \
    "${content}" "${pad}" "" \
    "${color}" "${GL_V}" "${C_RESET}"
}

badge() {
  local style="$1" text="$2"
  if [[ "${USE_COLOR}" -eq 1 ]]; then
    printf "%s %s %s" "${style}" "${text}" "${C_RESET}"
  else
    printf "[%s]" "${text}"
  fi
}

now_ms() {
  if [[ -n "${EPOCHREALTIME:-}" ]]; then
    local sec="${EPOCHREALTIME%.*}"
    local frac="${EPOCHREALTIME#*.}"
    frac="${frac:0:3}"
    while (( ${#frac} < 3 )); do frac="${frac}0"; done
    printf '%d' $(( sec * 1000 + 10#${frac} ))
  else
    printf '%d' $(( SECONDS * 1000 ))
  fi
}

fmt_ms() {
  local ms="${1:-0}"
  (( ms < 0 )) && ms=0
  if (( ms >= 60000 )); then
    local total_s=$(( ms / 1000 ))
    printf "%dm %02ds" $((total_s / 60)) $((total_s % 60))
  elif (( ms >= 1000 )); then
    printf "%d.%ds" $((ms / 1000)) $(((ms % 1000) / 100))
  else
    printf "%dms" "${ms}"
  fi
}

human_size() {
  local bytes="${1:-0}"
  if (( bytes >= 1073741824 )); then
    printf "%d.%d GB" $((bytes / 1073741824)) $(((bytes % 1073741824) * 10 / 1073741824))
  elif (( bytes >= 1048576 )); then
    printf "%d.%d MB" $((bytes / 1048576)) $(((bytes % 1048576) * 10 / 1048576))
  elif (( bytes >= 1024 )); then
    printf "%d.%d KB" $((bytes / 1024)) $(((bytes % 1024) * 10 / 1024))
  else
    printf "%d B" "${bytes}"
  fi
}

record_timing() {
  local label="$1" start_ms="$2"
  local dur=$(( $(now_ms) - start_ms ))
  (( dur < 0 )) && dur=0
  if [[ -n "${TIMINGS_FILE}" ]]; then
    local parent
    parent="$(dirname "${TIMINGS_FILE}")"
    if [[ -d "${parent}" ]]; then
      printf '%s|%d\n' "${label}" "${dur}" >> "${TIMINGS_FILE}"
    fi
  fi
}

build_bar() {
  local pct="$1" width="${2:-24}"
  (( pct < 0 )) && pct=0
  (( pct > 100 )) && pct=100
  local filled=$(( (pct * width) / 100 ))
  local empty=$(( width - filled ))
  local out="" i

  if (( pct >= 100 )); then
    repeat_char "${GL_BAR_FULL}" "${width}"
    _BAR="${C_GREEN}${_REP}${C_RESET}"
    return
  fi

  if [[ "${USE_TRUECOLOR}" -eq 1 && "${width}" -eq 24 ]]; then
    for ((i = 0; i < filled; i++)); do
      out+="${GRADIENT_24[${i}]}${GL_BAR_FULL}"
    done
    out+="${C_RESET}"
  else
    repeat_char "${GL_BAR_FULL}" "${filled}"
    out+="${C_ACCENT}${_REP}${C_RESET}"
  fi

  if (( empty > 0 )); then
    repeat_char "${GL_BAR_EMPTY}" "${empty}"
    out+="${C_BORDER}${_REP}${C_RESET}"
  fi
  _BAR="${out}"
}

build_pulse_bar() {
  local tick="$1" width="${2:-24}"
  local seg=5
  local span=$(( width - seg ))
  local cycle=$(( span * 2 ))
  local pos=$(( tick % cycle ))
  (( pos > span )) && pos=$(( cycle - pos ))
  local right=$(( span - pos ))
  local out=""
  if (( pos > 0 )); then
    repeat_char "${GL_BAR_EMPTY}" "${pos}"
    out+="${C_BORDER}${_REP}"
  fi
  repeat_char "${GL_BAR_FULL}" "${seg}"
  out+="${C_ACCENT}${_REP}"
  if (( right > 0 )); then
    repeat_char "${GL_BAR_EMPTY}" "${right}"
    out+="${C_BORDER}${_REP}"
  fi
  _BAR="${out}${C_RESET}"
}

build_timing_bar() {
  local val="$1" max_val="$2" width="${3:-18}"
  (( max_val <= 0 )) && max_val=1
  local eighths=$(( (val * width * 8) / max_val ))
  (( eighths > width * 8 )) && eighths=$(( width * 8 ))
  local full=$(( eighths / 8 ))
  local rem=$(( eighths % 8 ))
  local out=""
  if (( full > 0 )); then
    repeat_char "${FRAC_BLOCKS[8]}" "${full}"
    out+="${_REP}"
  fi
  if (( rem > 0 && full < width )); then
    out+="${FRAC_BLOCKS[${rem}]}"
  elif (( full == 0 && val > 0 )); then
    out+="${FRAC_BLOCKS[1]}"
  fi
  _BAR="${out}"
}

step_header() {
  local title="$1" tag="${2:-}"
  STEP_IDX=$((STEP_IDX + 1))
  local counter=""
  if (( STEP_TOTAL > 0 )); then
    counter="${C_MUTED}[${STEP_IDX}/${STEP_TOTAL}]${C_RESET} "
  fi
  local line="${counter}${C_BOLD}${C_ACCENT}${GL_ARROW}${C_RESET} ${C_BOLD}${C_WHITE}${title}${C_RESET}"
  [[ -n "${tag}" ]] && line+="  ${tag}"
  strip_ansi "${line}"
  local rem=$(( BOX_WIDTH - ${#_STRIPPED} - 1 ))
  (( rem < 2 )) && rem=2
  repeat_char "${GL_H}" "${rem}"
  printf "\n%s %s%s%s\n" "${line}" "${C_BORDER}" "${_REP}" "${C_RESET}"
}

print_kv() {
  local key="$1" val="$2"
  local max_val=$(( BOX_INNER - 19 ))
  strip_ansi "${val}"
  if (( ${#_STRIPPED} > max_val )) && [[ "${val}" != *$'\033'* ]]; then
    middle_trunc "${val}" "${max_val}"
    val="${_TRUNC}"
  fi
  box_row "  ${C_MUTED}$(printf '%-14s' "${key}")${C_RESET}  ${val}"
}

log_info() { printf "  %s%s%s %s\n" "${C_CYAN}" "${GL_DOT}" "${C_RESET}" "$1"; }
log_ok()   { printf "  %s%s%s %s\n" "${C_GREEN}" "${GL_OK}" "${C_RESET}" "$1"; }
log_warn() { printf "  %s%s%s %s%s%s\n" "${C_YELLOW}" "${GL_WARN}" "${C_RESET}" "${C_YELLOW}" "$1" "${C_RESET}"; }
log_err()  { printf "  %s%s%s %s%s%s\n" "${C_RED}" "${GL_ERR}" "${C_RESET}" "${C_RED}" "$1" "${C_RESET}" >&2; }

print_log_tail() {
  local logfile="$1" max_lines="${2:-40}"
  printf "\n" >&2
  box_top "${C_BOLD}${C_RED}LOG TAIL (last ${max_lines} lines)${C_RESET}" "" "${C_RED}" >&2
  local line clean
  while IFS= read -r line; do
    strip_ansi "${line}"
    middle_trunc "${_STRIPPED}" $(( BOX_INNER - 4 ))
    clean="${_TRUNC}"
    if [[ "${clean}" =~ (^|:[[:space:]])(fatal[[:space:]]+)?error: ]]; then
      box_row "  ${C_RED}${clean}${C_RESET}" "${C_RED}" >&2
    elif [[ "${clean}" =~ (^|:[[:space:]])warning: ]]; then
      box_row "  ${C_YELLOW}${clean}${C_RESET}" "${C_RED}" >&2
    elif [[ "${clean}" =~ (^|:[[:space:]])note: ]]; then
      box_row "  ${C_CYAN}${clean}${C_RESET}" "${C_RED}" >&2
    else
      box_row "  ${C_MUTED}${clean}${C_RESET}" "${C_RED}" >&2
    fi
  done < <(tail -n "${max_lines}" "${logfile}")
  box_bottom "${C_RED}" >&2
}

# ------------------------------------------------------------------------------
# Cleanup & Error Traps
# ------------------------------------------------------------------------------
cleanup() {
  local rc=$?
  if [[ "${IS_ANIM}" -eq 1 ]]; then
    printf '\033[?25h%s' "${C_RESET}"
  fi
  if [[ -n "${ACTIVE_PID}" ]] && kill -0 "${ACTIVE_PID}" 2>/dev/null; then
    kill -TERM "${ACTIVE_PID}" 2>/dev/null || true
    wait "${ACTIVE_PID}" 2>/dev/null || true
    ACTIVE_PID=""
  fi
  if [[ -n "${TMP_DIR}" && -d "${TMP_DIR}" ]]; then
    rm -rf "${TMP_DIR}"
  fi
  if [[ "${INSIDE_CONTAINER}" -eq 0 && -n "${TIMINGS_FILE}" && -f "${TIMINGS_FILE}" ]]; then
    rm -f "${TIMINGS_FILE}"
  fi
  return "${rc}"
}

on_error() {
  local code="$1"
  local line="$2"
  local cmd="$3"
  if [[ "${SUPPRESS_ERR_TRAP}" -eq 1 ]]; then
    return 0
  fi
  if [[ "${IS_ANIM}" -eq 1 ]]; then
    printf '\r\033[K\033[?25h%s' "${C_RESET}" >&2
  fi
  printf "\n" >&2
  box_top "${C_BOLD}${C_RED}BUILD FAILED${C_RESET}" "${C_MUTED}exit ${code} ${GL_SEP} line ${line}${C_RESET}" "${C_RED}" >&2
  local cmd_disp
  middle_trunc "${cmd}" $(( BOX_INNER - 16 ))
  cmd_disp="${_TRUNC}"
  box_row "  ${C_MUTED}Command:${C_RESET}    ${C_WHITE}${cmd_disp}${C_RESET}" "${C_RED}" >&2
  if [[ -f "${ERR_LOG_DEST}" ]]; then
    middle_trunc "${ERR_LOG_DEST#"${SCRIPT_DIR}/"}" $(( BOX_INNER - 16 ))
    box_row "  ${C_MUTED}Error log:${C_RESET}  ${C_YELLOW}${_TRUNC}${C_RESET}" "${C_RED}" >&2
  fi
  box_bottom "${C_RED}" >&2
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
trap 'on_error $? $LINENO "$BASH_COMMAND"' ERR

TMP_DIR="$(mktemp -d)"

# ------------------------------------------------------------------------------
# Live Progress Runner (spinner / bar / ETA / warning count / log tail)
# ------------------------------------------------------------------------------
run_with_progress() {
  local label="$1"
  local mode="$2"       # generic | make | cmake | git | dnf
  local est_total="$3"  # int (0 = indeterminate pulse)
  shift 3
  local -a cmd=("$@")

  local t0
  t0="$(now_ms)"

  # Plain streaming mode (non-TTY or --verbose)
  if [[ "${VERBOSE}" -eq 1 || "${IS_ANIM}" -eq 0 ]]; then
    printf "  %s%s%s %s%s%s\n" "${C_CYAN}" "${GL_ARROW}" "${C_RESET}" "${C_WHITE}" "${label}" "${C_RESET}"
    local rc=0
    "${cmd[@]}" || rc=$?
    local dt
    dt="$(fmt_ms $(( $(now_ms) - t0 )))"
    if [[ "${rc}" -eq 0 ]]; then
      printf "  %s%s%s %s  %s[%s]%s\n" "${C_GREEN}" "${GL_OK}" "${C_RESET}" "${label}" "${C_MUTED}" "${dt}" "${C_RESET}"
      return 0
    fi
    printf "  %s%s%s %s  %s(exit %d, %s)%s\n" "${C_RED}" "${GL_ERR}" "${C_RESET}" "${label}" "${C_RED}" "${rc}" "${dt}" "${C_RESET}" >&2
    SUPPRESS_ERR_TRAP=1
    return "${rc}"
  fi

  local log_file
  log_file="$(mktemp "${TMP_DIR}/run.XXXXXX.log")"
  printf '\033[?25l'

  "${cmd[@]}" >"${log_file}" 2>&1 &
  local cmd_pid=$!
  ACTIVE_PID="${cmd_pid}"

  local tick=0
  local nframes="${#SPINNER_FRAMES[@]}"
  local cur=0 tot="${est_total}" last_done=0
  local detail="" pct=0 eta_str=""

  local match_re='^[[:space:]]*(CC|CXX|AS|LD|SHLIB_LD|DED_CC|CG_CC|UI_CC|GAME_CC|AR|RANLIB|TOOLS_CC|BOTLIB_CC)[[:space:]]+'

  while kill -0 "${cmd_pid}" 2>/dev/null; do
    local frame="${SPINNER_FRAMES[$((tick % nframes))]}"
    local elapsed_ms=$(( $(now_ms) - t0 ))
    local elapsed_str
    elapsed_str="$(fmt_ms "${elapsed_ms}")"

    # Re-parse log every 2nd tick to keep CPU usage near zero
    if (( tick % 2 == 0 )) && [[ -s "${log_file}" ]]; then
      case "${mode}" in
        make)
          local cnt=0
          cnt="$(grep -cE "${match_re}" "${log_file}" 2>/dev/null)" || cnt=0
          if (( cnt == 0 )); then
            cnt="$(grep -v '^echo ' "${log_file}" 2>/dev/null | grep -cE '[[:space:]]-c[[:space:]]+.*\.c(pp)?([[:space:]]|$)' 2>/dev/null)" || cnt=0
          fi
          cur="${cnt}"
          last_done="${cnt}"
          local last_line=""
          last_line="$(tail -n 8 "${log_file}" 2>/dev/null | grep -E "${match_re}" | tail -n 1 || true)"
          if [[ -n "${last_line}" ]]; then
            local tok1 tok2
            read -r tok1 tok2 _ <<< "${last_line}"
            if [[ "${tok1}" == "LD" || "${tok1}" == "SHLIB_LD" ]]; then
              detail="link $(basename "${tok2}")"
            else
              detail="$(basename "${tok2}")"
            fi
          fi
          if (( tot > 0 )); then
            pct=$(( cur * 100 / tot ))
            (( pct > 99 )) && pct=99
            if (( cur >= 8 && elapsed_ms >= 2000 && cur < tot )); then
              local rem_ms=$(( elapsed_ms * (tot - cur) / cur ))
              eta_str="ETA $(fmt_ms "${rem_ms}")"
            else
              eta_str=""
            fi
          fi
          ;;
        cmake)
          local cm_line=""
          cm_line="$(grep -E '^\[[[:space:]]*[0-9]+/[0-9]+\]' "${log_file}" 2>/dev/null | tail -n 1 || true)"
          if [[ "${cm_line}" =~ ^\[[[:space:]]*([0-9]+)/([0-9]+)\][[:space:]]*(.*)$ ]]; then
            cur="${BASH_REMATCH[1]}"
            tot="${BASH_REMATCH[2]}"
            detail="${BASH_REMATCH[3]}"
            detail="${detail##* }"
            detail="$(basename "${detail}")"
            if (( tot > 0 )); then
              pct=$(( cur * 100 / tot ))
              (( pct > 99 )) && pct=99
            fi
          fi
          ;;
        git)
          local gline=""
          gline="$(tr '\r' '\n' < "${log_file}" 2>/dev/null | grep -E '[0-9]+%' | tail -n 1 || true)"
          if [[ "${gline}" =~ ([0-9]+)% ]]; then
            pct="${BASH_REMATCH[1]}"
            (( pct > 99 )) && pct=99
            detail="${gline%%:*}"
            tot=100
          fi
          ;;
        *)
          detail="$(tail -n 3 "${log_file}" 2>/dev/null | grep -v '^[[:space:]]*$' | tail -n 1 || true)"
          ;;
      esac
    fi

    local stats=""
    if (( tot > 0 )); then
      build_bar "${pct}" 24
      if [[ "${mode}" == "make" && "${cur}" -gt 0 ]]; then
        stats="$(printf '%3d%% %s(%d/%d)%s' "${pct}" "${C_MUTED}" "${cur}" "${tot}" "${C_RESET}")"
      else
        stats="$(printf '%3d%%' "${pct}")"
      fi
    else
      build_pulse_bar "${tick}" 24
      if [[ "${mode}" == "make" && "${cur}" -gt 0 ]]; then
        stats="${C_MUTED}${cur} units${C_RESET}"
      fi
    fi

    local meta="${C_MUTED}${elapsed_str}${C_RESET}"
    [[ -n "${eta_str}" ]] && meta+=" ${C_DIM}${GL_SEP} ${eta_str}${C_RESET}"

    local prefix="  ${C_CYAN}${frame}${C_RESET} ${C_WHITE}${label}${C_RESET}  ${_BAR}  ${stats}  ${meta}"
    strip_ansi "${prefix}"
    local avail=$(( TERM_COLS - ${#_STRIPPED} - 4 ))
    local suffix=""
    if [[ -n "${detail}" && "${avail}" -ge 8 ]]; then
      middle_trunc "${detail}" "${avail}"
      suffix="  ${C_MUTED}${GL_SEP} ${_TRUNC}${C_RESET}"
    fi

    printf "\r\033[K%s%s" "${prefix}" "${suffix}"
    tick=$((tick + 1))
    sleep 0.12
  done

  local rc=0
  wait "${cmd_pid}" || rc=$?
  ACTIVE_PID=""
  printf '\r\033[K\033[?25h'

  local dur_str
  dur_str="$(fmt_ms $(( $(now_ms) - t0 )))"

  if [[ "${rc}" -eq 0 ]]; then
    local extras=""
    if [[ "${mode}" == "make" && "${last_done}" -gt 0 ]]; then
      extras+=" ${C_MUTED}(${last_done} units)${C_RESET}"
      mkdir -p "${SCRIPT_DIR}/.deps"
      printf '%d\n' "${last_done}" > "${SCRIPT_DIR}/.deps/.make_units_${BASE_CC}${ARCH_SUFFIX:-}"
      local warn_cnt=0
      warn_cnt="$(grep -cE '(^|:[[:space:]])warning:' "${log_file}" 2>/dev/null)" || warn_cnt=0
      if (( warn_cnt > 0 )); then
        extras+=" ${C_YELLOW}${GL_SEP} ${warn_cnt} warn${C_RESET}"
      fi
    fi
    printf "  %s%s%s %s%s  %s%s%s\n" \
      "${C_GREEN}" "${GL_OK}" "${C_RESET}" \
      "${label}" "${extras}" \
      "${C_MUTED}" "${dur_str}" "${C_RESET}"
    rm -f "${log_file}"
    return 0
  fi

  mkdir -p "${SCRIPT_DIR}/.deps"
  cp -f "${log_file}" "${ERR_LOG_DEST}" 2>/dev/null || true
  printf "  %s%s%s %s%s  %s(exit %d, %s)%s\n" \
    "${C_RED}" "${GL_ERR}" "${C_RESET}" \
    "${C_RED}${label}${C_RESET}" "" \
    "${C_MUTED}" "${rc}" "${dur_str}" "${C_RESET}" >&2
  print_log_tail "${log_file}" 40
  log_err "Full output saved to ${ERR_LOG_DEST#"${SCRIPT_DIR}/"}"
  rm -f "${log_file}"
  SUPPRESS_ERR_TRAP=1
  return "${rc}"
}

# ------------------------------------------------------------------------------
# Banner & Help
# ------------------------------------------------------------------------------
print_banner() {
  local mode_pill="$1"
  shift
  local pills="${mode_pill}"
  local p
  for p in "$@"; do
    pills+=" ${p}"
  done

  printf "\n"
  box_top "" "${C_MUTED}v Sofia Edition${C_RESET}" "${C_CYAN}"
  box_row "  ${C_BOLD}${C_WHITE}${GL_DIAMOND} RealRTCW${C_RESET} ${C_MUTED}—${C_RESET} ${C_ACCENT}Sofia Edition${C_RESET}  ${C_DIM}${GL_SEP} Linux Build & Steam Pipeline${C_RESET}" "${C_CYAN}"
  box_row "  ${pills}" "${C_CYAN}"
  box_sep "${C_CYAN}"
}

usage() {
  printf "\n"
  printf "%s%sRealRTCW — Sofia Edition%s  %sNative Linux Build & Steam Staging Pipeline%s\n\n" \
    "${C_BOLD}" "${C_WHITE}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"

  printf "%sUSAGE%s\n" "${C_BOLD}${C_ACCENT}" "${C_RESET}"
  printf "  ./build.sh %s[OPTIONS]%s\n\n" "${C_CYAN}" "${C_RESET}"

  printf "%sBUILD OPTIONS%s\n" "${C_BOLD}${C_ACCENT}" "${C_RESET}"
  printf "  %s--clang%s         Compile with clang/clang++ and ThinLTO (-flto=thin) instead of GCC\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--portable%s      Build with -march=x86-64-v3 instead of -march=native\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--clean%s         Run 'make clean' before compiling\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--no-stage%s      Skip Steam staging, library bundling, and host ldd checks\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--pgo%s           2-pass PGO build %s(default: on; trains map for %ss then rebuilds)%s\n" "${C_CYAN}" "${C_RESET}" "${C_MUTED}" "${PGO_DURATION}" "${C_RESET}"
  printf "  %s--no-pgo%s        Disable 2-pass PGO for faster incremental builds\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s-v, --verbose%s   Stream raw build output instead of compact progress bars\n\n" "${C_CYAN}" "${C_RESET}"

  printf "%sTESTING & CLANG TOOLING%s\n" "${C_BOLD}${C_ACCENT}" "${C_RESET}"
  printf "  %s--test%s          Compile & run standalone tests/test_sofia_*.c unit tests\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--sanitizers%s    Run unit tests with ASan + UBSan (implies --test)\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--compile-db%s    Generate compile_commands.json via bear (implies clean compile)\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--tidy%s          Run clang-tidy static analysis on code/sofia/*/*.c\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s--format-check%s  Verify code/sofia/ & tests/ against .clang-format\n" "${C_CYAN}" "${C_RESET}"
  printf "  %s-h, --help%s      Show this help message\n\n" "${C_CYAN}" "${C_RESET}"

  printf "%sENVIRONMENT VARIABLES%s\n" "${C_BOLD}${C_ACCENT}" "${C_RESET}"
  printf "  %sREALRTCW_INSTALL_DIR%s    Target Steam staging directory\n" "${C_YELLOW}" "${C_RESET}"
  printf "  %sREALRTCW_DISTROBOX%s      Distrobox container name %s(default: fedora)%s\n" "${C_YELLOW}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %sREALRTCW_PORTABLE%s       Set to 1 for portable x86-64-v3 builds\n" "${C_YELLOW}" "${C_RESET}"
  printf "  %sREALRTCW_CLANG%s          Set to 1 to build with clang/clang++\n" "${C_YELLOW}" "${C_RESET}"
  printf "  %sREALRTCW_STEAM_API_SRC%s  Fallback path to libsteam_api.so\n" "${C_YELLOW}" "${C_RESET}"
  printf "  %sREALRTCW_PGO%s            Set to 0 to disable 2-pass PGO %s(default: 1)%s\n" "${C_YELLOW}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %sREALRTCW_PGO_DURATION%s   Seconds to run the PGO training map %s(default: 60)%s\n" "${C_YELLOW}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %sREALRTCW_PGO_MAP%s        Map to load for PGO training %s(default: escape1)%s\n" "${C_YELLOW}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %sREALRTCW_VERBOSE%s        Set to 1 to stream raw command output\n" "${C_YELLOW}" "${C_RESET}"
  printf "  %sNO_COLOR / FORCE_COLOR%s  Disable or force ANSI colors\n\n" "${C_YELLOW}" "${C_RESET}"

  printf "%sEXAMPLES%s\n" "${C_BOLD}${C_ACCENT}" "${C_RESET}"
  printf "  %s./build.sh%s                                       %s# Full 2-pass PGO + Steam stage%s\n" "${C_GREEN}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %s./build.sh --no-pgo --test%s                       %s# Fast incremental build + unit tests%s\n" "${C_GREEN}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %s./build.sh --clang --sanitizers --format-check%s   %s# Clang + ThinLTO + ASan/UBSan%s\n" "${C_GREEN}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
  printf "  %sREALRTCW_PGO_DURATION=45 ./build.sh%s              %s# Extended PGO training run%s\n\n" "${C_GREEN}" "${C_RESET}" "${C_MUTED}" "${C_RESET}"
}

# ------------------------------------------------------------------------------
# Argument Parsing
# ------------------------------------------------------------------------------
while [[ $# -gt 0 ]]; do
  case "$1" in
    --inside-container)
      INSIDE_CONTAINER=1
      ;;
    --portable)
      PORTABLE=1
      FORWARD_ARGS+=("--portable")
      PASS1_ARGS+=("--portable")
      PASS2_ARGS+=("--portable")
      ;;
    --clang)
      USE_CLANG=1
      FORWARD_ARGS+=("--clang")
      PASS1_ARGS+=("--clang")
      PASS2_ARGS+=("--clang")
      ;;
    -v|--verbose)
      VERBOSE=1
      FORWARD_ARGS+=("--verbose")
      PASS1_ARGS+=("--verbose")
      PASS2_ARGS+=("--verbose")
      ;;
    --test)
      RUN_TESTS=1
      FORWARD_ARGS+=("--test")
      PASS2_ARGS+=("--test")
      ;;
    --sanitizers|--asan)
      RUN_TESTS=1
      RUN_SANITIZERS=1
      FORWARD_ARGS+=("--sanitizers")
      PASS2_ARGS+=("--sanitizers")
      ;;
    --clean)
      CLEAN_BUILD=1
      FORWARD_ARGS+=("--clean")
      ;;
    --compile-db|--bear)
      GEN_COMPILE_DB=1
      FORWARD_ARGS+=("--compile-db")
      PASS2_ARGS+=("--compile-db")
      ;;
    --tidy)
      RUN_TIDY=1
      FORWARD_ARGS+=("--tidy")
      PASS2_ARGS+=("--tidy")
      ;;
    --format-check)
      CHECK_FORMAT=1
      FORWARD_ARGS+=("--format-check")
      PASS1_ARGS+=("--format-check")
      ;;
    --no-stage)
      NO_STAGE=1
      FORWARD_ARGS+=("--no-stage")
      ;;
    --pgo)
      USE_PGO=1
      PGO_EXPLICIT=1
      ;;
    --no-pgo)
      USE_PGO=0
      ;;
    --pgo-gen)
      PGO_PHASE="gen"
      ;;
    --pgo-use)
      PGO_PHASE="use"
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      log_err "Unknown option: $1"
      usage
      exit 2
      ;;
  esac
  shift
done

if [[ "${NO_STAGE}" -eq 1 && "${PGO_EXPLICIT}" -eq 0 ]]; then
  USE_PGO=0
fi

if [[ "${USE_PGO}" -eq 1 && "${NO_STAGE}" -eq 1 ]]; then
  log_err "--pgo cannot be combined with --no-stage (PGO needs staged binaries for the training run)"
  exit 2
fi

in_container() {
  [[ "${INSIDE_CONTAINER}" -eq 1 || -f /run/.containerenv || -n "${CONTAINER_ID:-}" ]]
}

# Helper to invoke build.sh inside Distrobox with forwarded UI/env vars
run_in_distrobox() {
  local extra_flags=()
  while [[ $# -gt 0 && "$1" != "--" ]]; do
    extra_flags+=("$1")
    shift
  done
  [[ "${1:-}" == "--" ]] && shift

  local fwd_force_color=""
  [[ "${USE_COLOR}" -eq 1 ]] && fwd_force_color="1"

  local rc=0
  SUPPRESS_ERR_TRAP=1
  distrobox enter "${DISTROBOX_NAME}" -- \
    env \
      REALRTCW_INSTALL_DIR="${INSTALL_DIR}" \
      REALRTCW_PORTABLE="${PORTABLE}" \
      REALRTCW_CLANG="${USE_CLANG}" \
      REALRTCW_STEAM_API_SRC="${STEAM_API_SRC}" \
      REALRTCW_VERBOSE="${VERBOSE}" \
      REALRTCW_TIMINGS_FILE="${TIMINGS_FILE}" \
      REALRTCW_COLS="${TERM_COLS}" \
      FORCE_COLOR="${fwd_force_color}" \
      NO_COLOR="${NO_COLOR:-}" \
      TERM="${TERM:-xterm-256color}" \
      COLORTERM="${COLORTERM:-}" \
    bash -lc 'cd "$1" && shift && exec ./build.sh --inside-container "$@"' \
    -- "${SCRIPT_DIR}" "${extra_flags[@]}" "$@" || rc=$?
  SUPPRESS_ERR_TRAP=0

  if [[ "${rc}" -ne 0 ]]; then
    log_err "Container step exited with status ${rc}"
    exit "${rc}"
  fi
}

print_timing_breakdown() {
  [[ -n "${TIMINGS_FILE}" && -s "${TIMINGS_FILE}" ]] || return 0
  local -a labels=() durs=()
  local max_d=1 lbl d
  while IFS='|' read -r lbl d; do
    [[ -z "${lbl}" || ! "${d}" =~ ^[0-9]+$ ]] && continue
    labels+=("${lbl}")
    durs+=("${d}")
    (( d > max_d )) && max_d="${d}"
  done < "${TIMINGS_FILE}"

  (( ${#labels[@]} == 0 )) && return 0

  box_row "  ${C_BOLD}${C_WHITE}Timing Breakdown${C_RESET}" "${C_GREEN}"
  local i bar_w=20
  local lbl_w=24
  for ((i = 0; i < ${#labels[@]}; i++)); do
    local d_fmt
    d_fmt="$(fmt_ms "${durs[${i}]}")"
    build_timing_bar "${durs[${i}]}" "${max_d}" "${bar_w}"
    local bar_color="${C_ACCENT}"
    (( durs[i] == max_d )) && bar_color="${C_CYAN}"
    middle_trunc "${labels[${i}]}" "${lbl_w}"
    box_row "$(printf '  %s%-*s%s  %s%7s%s  %s%s%s' \
      "${C_MUTED}" "${lbl_w}" "${_TRUNC}" "${C_RESET}" \
      "${C_WHITE}" "${d_fmt}" "${C_RESET}" \
      "${bar_color}" "${_BAR}" "${C_RESET}")" "${C_GREEN}"
  done
}

# ==============================================================================
# HOST-SIDE ENTRYPOINT: Dispatch into Distrobox, then verify ldd on host
# ==============================================================================
if ! in_container; then
  HOST_START_MS="$(now_ms)"
  mkdir -p "${SCRIPT_DIR}/.deps"
  TIMINGS_FILE="${SCRIPT_DIR}/.deps/.build-timings.$$"
  : > "${TIMINGS_FILE}"

  BUILD_MODE=$([[ "${PORTABLE}" -eq 1 ]] && echo "Portable (x86-64-v3)" || echo "Native (-march=native)")
  TOOLCHAIN=$([[ "${USE_CLANG}" -eq 1 ]] && echo "Clang + ThinLTO + mold" || echo "GCC + LTO + mold")

  PILLS=("$(badge "${BG_CYAN}" "HOST")")
  PILLS+=("$(badge "${BG_PURPLE}" "$([[ "${USE_CLANG}" -eq 1 ]] && echo "CLANG" || echo "GCC")")")
  PILLS+=("$(badge "${BG_SLATE}" "$([[ "${PORTABLE}" -eq 1 ]] && echo "X86-64-V3" || echo "NATIVE")")")
  if [[ "${USE_PGO}" -eq 1 ]]; then
    PILLS+=("$(badge "${BG_YELLOW}" "PGO 2-PASS")")
  else
    PILLS+=("$(badge "${BG_SLATE}" "NO PGO")")
  fi
  [[ "${RUN_SANITIZERS}" -eq 1 ]] && PILLS+=("$(badge "${BG_RED}" "ASAN+UBSAN")")
  [[ "${VERBOSE}" -eq 1 ]]        && PILLS+=("$(badge "${BG_SLATE}" "VERBOSE")")

  TOOLS_SUMMARY=()
  [[ "${RUN_TESTS}" -eq 1 ]]      && TOOLS_SUMMARY+=("tests$([[ "${RUN_SANITIZERS}" -eq 1 ]] && echo "+asan/ubsan" || true)")
  [[ "${GEN_COMPILE_DB}" -eq 1 ]] && TOOLS_SUMMARY+=("bear")
  [[ "${RUN_TIDY}" -eq 1 ]]       && TOOLS_SUMMARY+=("clang-tidy")
  [[ "${CHECK_FORMAT}" -eq 1 ]]   && TOOLS_SUMMARY+=("clang-format")

  print_banner "${PILLS[@]}"
  print_kv "Container"   "${C_WHITE}${DISTROBOX_NAME}${C_RESET}"
  print_kv "Toolchain"   "${C_WHITE}${TOOLCHAIN}${C_RESET}"
  print_kv "Build mode"  "${C_WHITE}${BUILD_MODE}${C_RESET}"
  print_kv "Install dir" "$([[ "${NO_STAGE}" -eq 1 ]] && printf '%sSkipped (--no-stage)%s' "${C_MUTED}" "${C_RESET}" || printf '%s' "${INSTALL_DIR}")"
  if [[ "${USE_PGO}" -eq 1 ]]; then
    print_kv "PGO profile" "${C_YELLOW}map=${PGO_MAP}${C_RESET} ${C_MUTED}${GL_SEP}${C_RESET} ${C_YELLOW}duration=${PGO_DURATION}s${C_RESET}"
  fi
  print_kv "Tooling"     "$([[ ${#TOOLS_SUMMARY[@]} -gt 0 ]] && printf '%s%s%s' "${C_CYAN}" "${TOOLS_SUMMARY[*]}" "${C_RESET}" || printf '%sStandard build%s' "${C_MUTED}" "${C_RESET}")"
  box_bottom "${C_CYAN}"

  if [[ "${USE_PGO}" -eq 1 ]]; then
    STEP_TOTAL=4
    mkdir -p "${PGO_DIR}"
    find "${PGO_DIR}" -maxdepth 1 \( -name '*.gcda' -o -name '*.profraw' -o -name 'default.profdata' \) -delete 2>/dev/null || true
    find "${PGO_DIR}" -mindepth 2 -name '*.gcda' -delete 2>/dev/null || true

    step_header "PGO Pass 1/2: Instrumented Build" "$(badge "${BG_YELLOW}" "PGO-GEN")"
    t_pgo1="$(now_ms)"
    run_in_distrobox --pgo-gen --clean -- ${PASS1_ARGS[@]+"${PASS1_ARGS[@]}"}
    record_timing "PGO Pass 1 (gen)" "${t_pgo1}"

    step_header "PGO Training Run" "$(badge "${BG_YELLOW}" "${PGO_MAP} ${GL_SEP} ${PGO_DURATION}s")"
    t_train="$(now_ms)"
    mkdir -p "${PGO_DIR}/home"
    (
      cd "${INSTALL_DIR}"
      LLVM_PROFILE_FILE="${PGO_DIR}/default_%p_%m.profraw" \
        ./RealRTCW.x86_64 \
          +set fs_homepath "${PGO_DIR}/home" \
          +set cl_skipBriefing 1 \
          +set r_sofiaRenderScale 1.0 \
          +set sv_pure 0 \
          +set r_fullscreen 0 \
          +set r_mode 4 \
          +set in_nograb 1 \
          +set s_muteWhenUnfocused 1 \
          +set sofia_profiler 0 \
          +set cl_yawspeed 60 \
          +map "${PGO_MAP}" \
          +wait 200 \
          +right \
          >/dev/null 2>&1
    ) &
    GAME_PID=$!
    ACTIVE_PID="${GAME_PID}"

    if [[ "${IS_ANIM}" -eq 1 ]]; then
      printf '\033[?25l'
    else
      log_info "Training on ${PGO_MAP} for ${PGO_DURATION}s (PID ${GAME_PID})..."
    fi

    train_ms=$(( PGO_DURATION * 1000 ))
    tick=0
    while true; do
      if ! kill -0 "${GAME_PID}" 2>/dev/null; then
        [[ "${IS_ANIM}" -eq 1 ]] && printf '\r\033[K\033[?25h'
        ACTIVE_PID=""
        log_err "RealRTCW.x86_64 exited unexpectedly during PGO training run"
        exit 1
      fi
      el_ms=$(( $(now_ms) - t_train ))
      if (( el_ms >= train_ms )); then
        break
      fi
      if [[ "${IS_ANIM}" -eq 1 ]]; then
        pct=$(( el_ms * 100 / train_ms ))
        frame="${SPINNER_FRAMES[$((tick % ${#SPINNER_FRAMES[@]}))]}"
        build_bar "${pct}" 24
        printf "\r\033[K  %s%s%s Training %-12s %s  %3d%%  %s%s / %ds  %s PID %d%s" \
          "${C_YELLOW}" "${frame}" "${C_RESET}" \
          "${PGO_MAP}" "${_BAR}" "${pct}" \
          "${C_WHITE}" "$(fmt_ms "${el_ms}")" "${PGO_DURATION}" \
          "${C_MUTED}${GL_SEP}" "${GAME_PID}" "${C_RESET}"
      fi
      tick=$((tick + 1))
      sleep 0.2
    done

    if [[ "${IS_ANIM}" -eq 1 ]]; then
      printf "\r\033[K  %s%s%s Stopping training run (SIGTERM) to flush profile data..." \
        "${C_YELLOW}" "${GL_DOT}" "${C_RESET}"
    else
      log_info "Stopping training run (SIGTERM) to flush profile data..."
    fi
    kill -TERM "${GAME_PID}" 2>/dev/null || true
    wait "${GAME_PID}" 2>/dev/null || true
    ACTIVE_PID=""
    [[ "${IS_ANIM}" -eq 1 ]] && printf '\r\033[K\033[?25h'
    record_timing "PGO Train (${PGO_MAP})" "${t_train}"
    log_ok "Training completed in $(fmt_ms $(( $(now_ms) - t_train )))"

    PGO_FILES=()
    if [[ "${USE_CLANG}" -eq 1 ]]; then
      PGO_FILES=("${PGO_DIR}"/*.profraw)
    else
      while IFS= read -r -d '' f; do
        PGO_FILES+=("$f")
      done < <(find "${PGO_DIR}" -name '*.gcda' -print0 2>/dev/null || true)
    fi
    if [[ ${#PGO_FILES[@]} -eq 0 ]]; then
      log_err "No PGO profile data generated in ${PGO_DIR}"
      exit 1
    fi
    PGO_BYTES=0
    for pf in "${PGO_FILES[@]}"; do
      if [[ -f "${pf}" ]]; then
        sz="$(stat -c%s "${pf}" 2>/dev/null || echo 0)"
        PGO_BYTES=$(( PGO_BYTES + sz ))
      fi
    done
    log_ok "Collected ${#PGO_FILES[@]} profile file(s) (${C_WHITE}$(human_size "${PGO_BYTES}")${C_RESET})"

    step_header "PGO Pass 2/2: Profile-Guided Rebuild" "$(badge "${BG_GREEN}" "PGO-USE")"
    t_pgo2="$(now_ms)"
    run_in_distrobox --pgo-use --clean -- ${PASS2_ARGS[@]+"${PASS2_ARGS[@]}"}
    record_timing "PGO Pass 2 (use)" "${t_pgo2}"
  else
    STEP_TOTAL=$([[ "${NO_STAGE}" -eq 1 ]] && echo 1 || echo 2)
    step_header "Container Build Pipeline" "$(badge "${BG_CYAN}" "${DISTROBOX_NAME}")"
    t_box="$(now_ms)"
    run_in_distrobox -- ${FORWARD_ARGS[@]+"${FORWARD_ARGS[@]}"}
    record_timing "Container build" "${t_box}"
  fi

  if [[ "${NO_STAGE}" -eq 1 ]]; then
    ELAPSED="$(fmt_ms $(( $(now_ms) - HOST_START_MS )))"
    printf "\n"
    box_top "${C_BOLD}${C_GREEN}${GL_OK} BUILD & TOOLING PASSED${C_RESET}" "${C_WHITE}${ELAPSED}${C_RESET}" "${C_GREEN}"
    print_timing_breakdown
    box_sep "${C_GREEN}"
    box_row "  ${C_MUTED}Staging & host ldd check skipped (--no-stage)${C_RESET}" "${C_GREEN}"
    if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
      middle_trunc "${SCRIPT_DIR}/compile_commands.json" $(( BOX_INNER - 26 ))
      box_row "  ${C_BOLD}${C_WHITE}compile_commands.json${C_RESET}  ${C_CYAN}${_TRUNC}${C_RESET}" "${C_GREEN}"
    fi
    box_bottom "${C_GREEN}"
    printf "\n"
    exit 0
  fi

  step_header "Host-Side Portability Check (ldd)" "$(badge "${BG_SLATE}" "HOST")"
  t_ldd="$(now_ms)"
  CHECK_BINS=(
    "${INSTALL_DIR}/launcher"
    "${INSTALL_DIR}/RealRTCW.x86_64"
    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
    "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
    "${INSTALL_DIR}/main/"*.sp.x86_64.so
  )
  [[ -f "${INSTALL_DIR}/lib/libopenal.so.1" ]] && CHECK_BINS+=("${INSTALL_DIR}/lib/libopenal.so.1")
  [[ -f "${INSTALL_DIR}/lib/libsteam_api.so" ]] && CHECK_BINS+=("${INSTALL_DIR}/lib/libsteam_api.so")

  FAILED=0
  for bin in "${CHECK_BINS[@]}"; do
    rel_name="${bin#"${INSTALL_DIR}/"}"
    ldd_out="$(ldd "${bin}" 2>&1 || true)"
    dep_count="$(grep -c '=>' <<< "${ldd_out}" 2>/dev/null)" || dep_count=0
    fsize="$(stat -c%s "${bin}" 2>/dev/null || echo 0)"
    if grep -Eq "not found|not a dynamic executable" <<< "${ldd_out}"; then
      printf "  %s %-36s  %s%s%s\n" \
        "$(badge "${BG_RED}" "FAIL")" "${rel_name}" "${C_MUTED}" "$(human_size "${fsize}")" "${C_RESET}"
      while IFS= read -r err_line; do
        printf "         %s%s%s\n" "${C_RED}" "${err_line}" "${C_RESET}"
      done < <(grep -E "not found|not a dynamic executable" <<< "${ldd_out}")
      FAILED=1
    else
      printf "  %s %-36s  %s%2d deps %s %8s%s\n" \
        "$(badge "${BG_GREEN}" "PASS")" "${rel_name}" \
        "${C_MUTED}" "${dep_count}" "${GL_SEP}" "$(human_size "${fsize}")" "${C_RESET}"
    fi
  done
  record_timing "Host ldd check" "${t_ldd}"

  if [[ "${FAILED}" -ne 0 ]]; then
    log_err "Host-side ldd portability check failed."
    exit 1
  fi

  # Collect artifact stats for the summary card
  ENG_SZ="$(human_size "$(stat -c%s "${INSTALL_DIR}/RealRTCW.x86_64" 2>/dev/null || echo 0)")"
  LIB_FILES=("${INSTALL_DIR}/lib/"*.so*)
  LIB_TOTAL_BYTES=0
  for lf in "${LIB_FILES[@]}"; do
    [[ -f "${lf}" ]] && LIB_TOTAL_BYTES=$(( LIB_TOTAL_BYTES + $(stat -c%s "${lf}" 2>/dev/null || echo 0) ))
  done
  STEAM_API_STATUS=$([[ -f "${INSTALL_DIR}/lib/libsteam_api.so" ]] && printf '%spresent%s' "${C_GREEN}" "${C_RESET}" || printf '%smissing (offline)%s' "${C_YELLOW}" "${C_RESET}")

  ELAPSED="$(fmt_ms $(( $(now_ms) - HOST_START_MS )))"
  printf "\n"
  box_top "${C_BOLD}${C_GREEN}${GL_OK} BUILD & VERIFICATION PASSED${C_RESET}" "${C_WHITE}${ELAPSED}${C_RESET}" "${C_GREEN}"
  print_timing_breakdown
  box_sep "${C_GREEN}"
  box_row "  ${C_BOLD}${C_WHITE}Staged Artifacts${C_RESET}" "${C_GREEN}"
  box_row "  ${C_MUTED}Engine binary${C_RESET}   ${C_WHITE}${ENG_SZ}${C_RESET}   ${C_MUTED}Bundled lib/${C_RESET}  ${C_WHITE}${#LIB_FILES[@]} libs${C_RESET} ${C_MUTED}($(human_size "${LIB_TOTAL_BYTES}"))${C_RESET}   ${C_MUTED}Steam API${C_RESET}  ${STEAM_API_STATUS}" "${C_GREEN}"
  box_sep "${C_GREEN}"
  box_row "  ${C_BOLD}${C_WHITE}Steam Launch Options${C_RESET}" "${C_GREEN}"
  box_row "    ${C_CYAN}./launcher # %command%${C_RESET}" "${C_GREEN}"
  box_row "  ${C_BOLD}${C_WHITE}Direct Launch${C_RESET}" "${C_GREEN}"
  direct_cmd="cd \"${INSTALL_DIR}\" && ./launcher"
  middle_trunc "${direct_cmd}" $(( BOX_INNER - 6 ))
  box_row "    ${C_CYAN}${_TRUNC}${C_RESET}" "${C_GREEN}"
  box_bottom "${C_GREEN}"
  printf "\n"
  exit 0
fi

# ==============================================================================
# INSIDE DISTROBOX: Build, Tooling, Test, Stage, Bundle & Patch RPATHs
# ==============================================================================
cd "${SCRIPT_DIR}"
CONTAINER_START_MS="$(now_ms)"

# If --tidy is requested without an existing compilation database, generate one
if [[ "${RUN_TIDY}" -eq 1 && ! -s "${SCRIPT_DIR}/compile_commands.json" ]]; then
  GEN_COMPILE_DB=1
fi

if [[ "${PORTABLE}" -eq 1 ]]; then
  CPU_FLAGS=(-march=x86-64-v3)
  ARCH_SUFFIX="-portable"
else
  CPU_FLAGS=(-march=native -mtune=native)
  ARCH_SUFFIX=""
fi

if [[ "${USE_CLANG}" -eq 1 ]]; then
  BASE_CC="clang"
  BASE_CXX="clang++"
  LTO_FLAG="-flto=thin"
  MIMALLOC_BUILD_SUBDIR="build-clang${ARCH_SUFFIX}"
  CMAKE_COMPILER_ARGS=(-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++)
else
  BASE_CC="gcc"
  BASE_CXX="g++"
  LTO_FLAG="-flto=auto"
  MIMALLOC_BUILD_SUBDIR="build${ARCH_SUFFIX}"
  CMAKE_COMPILER_ARGS=()
fi

# Compute exact container step total
STEP_IDX=0
STEP_TOTAL=4 # deps, mimalloc, compile, tests
[[ "${CHECK_FORMAT}" -eq 1 ]] && STEP_TOTAL=$((STEP_TOTAL + 1))
[[ "${RUN_TIDY}" -eq 1 ]]     && STEP_TOTAL=$((STEP_TOTAL + 1))
[[ "${NO_STAGE}" -eq 0 ]]     && STEP_TOTAL=$((STEP_TOTAL + 2))

PHASE_TAG=""
if [[ "${PGO_PHASE}" == "gen" ]]; then
  PHASE_TAG=" $(badge "${BG_YELLOW}" "PGO 1/2")"
elif [[ "${PGO_PHASE}" == "use" ]]; then
  PHASE_TAG=" $(badge "${BG_GREEN}" "PGO 2/2")"
fi

# Compact container sub-header (host already drew the main banner)
printf "\n  %s %s %s%s\n" \
  "$(badge "${BG_SLATE}" "BOX: ${CONTAINER_ID:-${DISTROBOX_NAME}}")" \
  "$(badge "${BG_PURPLE}" "${BASE_CC^^} + ${LTO_FLAG}")" \
  "$(badge "${BG_CYAN}" "$([[ "${PORTABLE}" -eq 1 ]] && echo "x86-64-v3" || echo "native")")"\
  "${PHASE_TAG}"

# ------------------------------------------------------------------------------
# Container Step: Build & Tooling Dependencies
# ------------------------------------------------------------------------------
step_header "Container Build Dependencies"
REQUIRED_PKGS=(
  sdl3 libavcodec libavformat libavutil libswscale libswresample
  openal zlib ogg vorbisfile vorbis opus opusfile freetype2
)
REQUIRED_TOOLS=(patchelf mold cmake ninja gcc g++ make git)
EXTRA_DNF_PKGS=()

if [[ "${USE_CLANG}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(clang clang++)
  [[ "${PGO_PHASE}" == "use" ]] && REQUIRED_TOOLS+=(llvm-profdata)
  EXTRA_DNF_PKGS+=(clang llvm)
fi
if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(bear)
  EXTRA_DNF_PKGS+=(bear)
fi
if [[ "${RUN_TIDY}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(clang-tidy)
  EXTRA_DNF_PKGS+=(clang-tools-extra)
fi
if [[ "${CHECK_FORMAT}" -eq 1 ]]; then
  REQUIRED_TOOLS+=(clang-format)
  EXTRA_DNF_PKGS+=(clang-tools-extra)
fi

NEED_INSTALL=0
if ! pkg-config --exists "${REQUIRED_PKGS[@]}" 2>/dev/null; then
  NEED_INSTALL=1
fi
for tool in "${REQUIRED_TOOLS[@]}"; do
  if ! command -v "${tool}" >/dev/null 2>&1; then
    NEED_INSTALL=1
    break
  fi
done
if [[ "${RUN_SANITIZERS}" -eq 1 ]]; then
  if [[ "${USE_CLANG}" -eq 1 ]]; then
    if ! rpm -q compiler-rt >/dev/null 2>&1; then
      NEED_INSTALL=1
      EXTRA_DNF_PKGS+=(compiler-rt)
    fi
  else
    if ! rpm -q libasan libubsan >/dev/null 2>&1; then
      NEED_INSTALL=1
      EXTRA_DNF_PKGS+=(libasan libubsan)
    fi
  fi
fi

if [[ "${NEED_INSTALL}" -eq 1 ]]; then
  DNF_PKGS=(
    SDL3-devel ffmpeg-devel openal-soft-devel zlib-devel
    libogg-devel libvorbis-devel opus-devel opusfile-devel freetype-devel
    patchelf mold cmake ninja-build gcc gcc-c++ make git
    ${EXTRA_DNF_PKGS[@]+"${EXTRA_DNF_PKGS[@]}"}
  )
  if sudo -n true 2>/dev/null; then
    if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
      run_with_progress "Enabling RPM Fusion Free" dnf 0 \
        sudo dnf install -y "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
    fi
    run_with_progress "Installing Fedora / RPM Fusion packages" dnf 0 \
      sudo dnf install -y --allowerasing "${DNF_PKGS[@]}"
  else
    log_info "Installing missing Fedora / RPM Fusion dependencies (sudo may prompt)..."
    if ! rpm -q rpmfusion-free-release >/dev/null 2>&1; then
      sudo dnf install -y \
        "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"
    fi
    sudo dnf install -y --allowerasing "${DNF_PKGS[@]}"
    log_ok "Dependencies installed"
  fi
else
  log_ok "All ${#REQUIRED_PKGS[@]} pkg-config libraries and ${#REQUIRED_TOOLS[@]} build tools present"
fi

# Compiler cache setup (bypassed during PGO and --compile-db)
CC_CMD=("${BASE_CC}")
CXX_CMD=("${BASE_CXX}")
if [[ -n "${PGO_PHASE}" ]]; then
  log_info "Compiler cache: ${C_MUTED}bypassed during PGO (${PGO_PHASE})${C_RESET}"
elif [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  log_info "Compiler cache: ${C_MUTED}bypassed during --compile-db for clean bear capture${C_RESET}"
elif command -v sccache >/dev/null 2>&1; then
  CC_CMD=(sccache "${BASE_CC}")
  CXX_CMD=(sccache "${BASE_CXX}")
  log_ok "Compiler cache: ${C_WHITE}sccache${C_RESET} (${BASE_CC}/${BASE_CXX})"
elif command -v ccache >/dev/null 2>&1; then
  CC_CMD=(ccache "${BASE_CC}")
  CXX_CMD=(ccache "${BASE_CXX}")
  log_ok "Compiler cache: ${C_WHITE}ccache${C_RESET} (${BASE_CC}/${BASE_CXX})"
else
  log_info "Compiler cache: ${C_MUTED}none (using plain ${BASE_CC}/${BASE_CXX})${C_RESET}"
fi

# ------------------------------------------------------------------------------
# Optional Pre-Check: clang-format Verification (--format-check)
# ------------------------------------------------------------------------------
if [[ "${CHECK_FORMAT}" -eq 1 ]]; then
  step_header "Clang-Format Verification" "$(badge "${BG_SLATE}" "code/sofia/ & tests/")"
  SOFIA_FMT_FILES=(
    "${SCRIPT_DIR}/code/sofia"/*/*.c
    "${SCRIPT_DIR}/code/sofia"/*/*.h
    "${SCRIPT_DIR}/tests"/test_sofia_*.c
  )
  if [[ ${#SOFIA_FMT_FILES[@]} -eq 0 ]]; then
    log_warn "No Sofia source/test files found to check"
  else
    fmt_log="${TMP_DIR}/clang-format.log"
    if clang-format --dry-run --Werror "${SOFIA_FMT_FILES[@]}" >"${fmt_log}" 2>&1; then
      log_ok "All ${#SOFIA_FMT_FILES[@]} Sofia files match .clang-format"
    else
      log_err "Formatting drift detected:"
      print_log_tail "${fmt_log}" 25
      log_info "Fix with: ${C_CYAN}clang-format -i code/sofia/*/*.{h,c} tests/test_sofia_*.c${C_RESET}"
      exit 1
    fi
  fi
fi

# ------------------------------------------------------------------------------
# Container Step: Static libmimalloc.a
# ------------------------------------------------------------------------------
step_header "Static Allocator" "$(badge "${BG_SLATE}" "mimalloc ${MIMALLOC_VERSION}")"
MIMALLOC_DIR="${SCRIPT_DIR}/.deps/mimalloc"
MIMALLOC_BUILD="${MIMALLOC_DIR}/${MIMALLOC_BUILD_SUBDIR}"
MIMALLOC_LIB="${MIMALLOC_BUILD}/libmimalloc.a"

if [[ ! -f "${MIMALLOC_LIB}" ]]; then
  mkdir -p "${SCRIPT_DIR}/.deps"
  if [[ ! -d "${MIMALLOC_DIR}/.git" ]]; then
    run_with_progress "Cloning mimalloc ${MIMALLOC_VERSION}" git 100 \
      git clone --progress --depth 1 --branch "${MIMALLOC_VERSION}" \
        https://github.com/microsoft/mimalloc.git "${MIMALLOC_DIR}"
  fi
  run_with_progress "Configuring mimalloc (${BASE_CC})" generic 0 \
    cmake -S "${MIMALLOC_DIR}" -B "${MIMALLOC_BUILD}" -G Ninja \
      ${CMAKE_COMPILER_ARGS[@]+"${CMAKE_COMPILER_ARGS[@]}"} \
      -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_C_FLAGS="-O3 ${CPU_FLAGS[*]} -fno-semantic-interposition -fno-plt" \
      -DMI_BUILD_STATIC=ON \
      -DMI_BUILD_SHARED=OFF \
      -DMI_BUILD_OBJECT=OFF \
      -DMI_BUILD_TESTS=OFF \
      -DMI_OVERRIDE=ON
  run_with_progress "Building libmimalloc.a" cmake 0 \
    cmake --build "${MIMALLOC_BUILD}" -j"$(nproc)"
else
  mm_sz="$(human_size "$(stat -c%s "${MIMALLOC_LIB}" 2>/dev/null || echo 0)")"
  log_ok "Using cached ${C_WHITE}${MIMALLOC_LIB#"${SCRIPT_DIR}/"}${C_RESET} ${C_MUTED}(${mm_sz})${C_RESET}"
fi

# ------------------------------------------------------------------------------
# Container Step: Compile RealRTCW (+ Optional Bear compile_commands.json)
# ------------------------------------------------------------------------------
step_header "Compiling RealRTCW" "$(badge "${BG_PURPLE}" "${BASE_CC} + mold + mimalloc + ${LTO_FLAG}")"

if [[ "${GEN_COMPILE_DB}" -eq 1 && "${CLEAN_BUILD}" -eq 0 ]]; then
  log_info "Forcing 'make clean' so bear records every translation unit..."
  CLEAN_BUILD=1
fi

if [[ "${CLEAN_BUILD}" -eq 1 ]]; then
  run_with_progress "Cleaning previous build artifacts" generic 0 \
    make STEAM=1 clean
fi

PGO_FLAGS=""
if [[ "${PGO_PHASE}" == "gen" ]]; then
  PGO_FLAGS="-fprofile-generate=${PGO_DIR}"
  log_info "PGO mode: ${C_YELLOW}generate${C_RESET} ${C_MUTED}(${PGO_DIR#"${SCRIPT_DIR}/"})${C_RESET}"
elif [[ "${PGO_PHASE}" == "use" ]]; then
  if [[ "${USE_CLANG}" -eq 1 ]]; then
    run_with_progress "Merging Clang PGO profiles (llvm-profdata)" generic 0 \
      llvm-profdata merge -output="${PGO_DIR}/default.profdata" "${PGO_DIR}"/*.profraw
    PGO_FLAGS="-fprofile-use=${PGO_DIR}/default.profdata"
  else
    PGO_FLAGS="-fprofile-use=${PGO_DIR} -fprofile-correction"
  fi
  log_info "PGO mode: ${C_GREEN}use${C_RESET} ${C_MUTED}(${PGO_FLAGS})${C_RESET}"
fi

# Note: -fno-math-errno -fno-trapping-math replaces -ffast-math so isfinite()
# NaN/Inf guards and IEEE-754 audio/BSP denormals stay intact.
MAKE_CMD=(
  make -j"$(nproc)"
  STEAM=1
  USE_INTERNAL_LIBS=1
  USE_INTERNAL_ZLIB=0
  USE_INTERNAL_OGG=0
  USE_INTERNAL_VORBIS=0
  USE_INTERNAL_OPUS=0
  USE_INTERNAL_FREETYPE=0
  CC="${CC_CMD[*]}"
  CXX="${CXX_CMD[*]}"
  OPTIMIZE="-O3 ${CPU_FLAGS[*]} ${LTO_FLAG} ${PGO_FLAGS} -fno-semantic-interposition -fno-plt -fno-math-errno -fno-trapping-math"
  OPTIMIZEVM="-O3 ${CPU_FLAGS[*]} ${LTO_FLAG} ${PGO_FLAGS} -fno-semantic-interposition -fno-plt"
  LDFLAGS="-fuse-ld=mold ${LTO_FLAG} ${PGO_FLAGS} -Wl,--disable-new-dtags -Wl,-rpath,'\$ORIGIN/lib'"
  CLIENT_LDFLAGS="-Wl,--whole-archive ${MIMALLOC_LIB} -Wl,--no-whole-archive"
)

# Use cached unit count for clean build progress bars & ETA
EST_UNITS=0
UNITS_CACHE="${SCRIPT_DIR}/.deps/.make_units_${BASE_CC}${ARCH_SUFFIX:-}"
if [[ "${CLEAN_BUILD}" -eq 1 && -s "${UNITS_CACHE}" ]]; then
  cached_u="$(<"${UNITS_CACHE}")"
  [[ "${cached_u}" =~ ^[0-9]+$ ]] && EST_UNITS="${cached_u}"
fi

if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  run_with_progress "Compiling engine & capturing compile_commands.json" make "${EST_UNITS}" \
    bear --output "${SCRIPT_DIR}/compile_commands.json" -- "${MAKE_CMD[@]}"
else
  run_with_progress "Compiling engine & game modules" make "${EST_UNITS}" \
    "${MAKE_CMD[@]}"
fi

BUILD_OUT="${SCRIPT_DIR}/build/release-linux-x86_64-steam"
if [[ ! -f "${BUILD_OUT}/RealRTCW.x86_64" ]]; then
  log_err "Expected binary not found at ${BUILD_OUT}/RealRTCW.x86_64"
  exit 1
fi

# Sanitize GCC-only flags from compile_commands.json so clangd/clang-tidy stay clean
if [[ "${GEN_COMPILE_DB}" -eq 1 && -s "${SCRIPT_DIR}/compile_commands.json" ]]; then
  if [[ "${USE_CLANG}" -eq 0 ]] && command -v python3 >/dev/null 2>&1; then
    python3 - "${SCRIPT_DIR}/compile_commands.json" <<'PYEOF'
import json, shlex, sys
path = sys.argv[1]
drop = {"-flto=auto", "-fuse-ld=mold"}
with open(path, "r", encoding="utf-8") as f:
    db = json.load(f)
for entry in db:
    if "arguments" in entry:
        entry["arguments"] = [a for a in entry["arguments"] if a not in drop]
    elif "command" in entry:
        args = [a for a in shlex.split(entry["command"]) if a not in drop]
        entry["command"] = shlex.join(args)
with open(path, "w", encoding="utf-8") as f:
    json.dump(db, f, indent=2)
PYEOF
  fi
  DB_COUNT="$(grep -c '"file":' "${SCRIPT_DIR}/compile_commands.json" 2>/dev/null)" || DB_COUNT=0
  log_ok "Generated compile_commands.json (${C_WHITE}${DB_COUNT}${C_RESET} translation units)"
fi

# ------------------------------------------------------------------------------
# Optional Static Analysis: clang-tidy on code/sofia/ (--tidy)
# ------------------------------------------------------------------------------
if [[ "${RUN_TIDY}" -eq 1 ]]; then
  step_header "Static Analysis" "$(badge "${BG_SLATE}" "clang-tidy ${GL_SEP} code/sofia/")"
  SOFIA_C_FILES=("${SCRIPT_DIR}/code/sofia"/*/*.c)
  TIDY_CHECKS="-*,clang-analyzer-*,bugprone-*,performance-*,portability-*,-bugprone-easily-swappable-parameters,-bugprone-narrowing-conversions,-bugprone-branch-clone"
  TIDY_FAILED=0
  TIDY_WARNS=0

  for src in "${SOFIA_C_FILES[@]}"; do
    rel_src="${src#"${SCRIPT_DIR}/"}"
    t_f="$(now_ms)"
    tidy_out="$(clang-tidy -p "${SCRIPT_DIR}" --checks="${TIDY_CHECKS}" --quiet "${src}" 2>&1 || true)"
    dt_f="$(fmt_ms $(( $(now_ms) - t_f )))"
    if grep -Eq "warning:|error:" <<< "${tidy_out}"; then
      if grep -q "error:" <<< "${tidy_out}"; then
        printf "  %s %-46s %s%s%s\n" "$(badge "${BG_RED}" "FAIL")" "${rel_src}" "${C_MUTED}" "${dt_f}" "${C_RESET}"
        TIDY_FAILED=1
      else
        printf "  %s %-46s %s%s%s\n" "$(badge "${BG_YELLOW}" "WARN")" "${rel_src}" "${C_MUTED}" "${dt_f}" "${C_RESET}"
        TIDY_WARNS=$((TIDY_WARNS + 1))
      fi
      printf "%s\n" "${tidy_out}" | sed "s/^/         /"
    else
      printf "  %s %-46s %s%s%s\n" "$(badge "${BG_GREEN}" "PASS")" "${rel_src}" "${C_MUTED}" "${dt_f}" "${C_RESET}"
    fi
  done

  if [[ "${TIDY_FAILED}" -ne 0 ]]; then
    log_err "clang-tidy reported errors in code/sofia/"
    exit 1
  fi
  log_ok "clang-tidy finished across ${#SOFIA_C_FILES[@]} files (${TIDY_WARNS} with warnings)"
fi

# ------------------------------------------------------------------------------
# Container Step: Optional Standalone Sofia Unit Tests (--test / --sanitizers)
# ------------------------------------------------------------------------------
step_header "Standalone Sofia Unit Tests" "$([[ "${RUN_SANITIZERS}" -eq 1 ]] && badge "${BG_RED}" "ASan + UBSan" || printf '')"
if [[ "${RUN_TESTS}" -eq 1 ]]; then
  TEST_FILES=("${SCRIPT_DIR}/tests"/test_sofia_*.c)
  if [[ ${#TEST_FILES[@]} -eq 0 ]]; then
    log_warn "No tests matching tests/test_sofia_*.c found"
  else
    TEST_TMP="$(mktemp -d "${TMP_DIR}/tests.XXXXXX")"
    TEST_FAILED=0
    TEST_PASSED=0
    if [[ "${RUN_SANITIZERS}" -eq 1 ]]; then
      TEST_CFLAGS=(-O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-omit-frame-pointer)
      log_info "Sanitizers enabled: AddressSanitizer + UndefinedBehaviorSanitizer (${BASE_CC})"
    else
      TEST_CFLAGS=(-O2 -Wall -Wextra -Werror)
    fi

    for test_src in "${TEST_FILES[@]}"; do
      test_name="$(basename "${test_src}" .c)"
      test_bin="${TEST_TMP}/${test_name}"
      test_log="${TEST_TMP}/${test_name}.log"
      t_t="$(now_ms)"
      if "${BASE_CC}" "${TEST_CFLAGS[@]}" "${test_src}" -o "${test_bin}" -lm >"${test_log}" 2>&1 && \
         ASAN_OPTIONS="${ASAN_OPTIONS:-detect_leaks=0:halt_on_error=1}" \
         UBSAN_OPTIONS="${UBSAN_OPTIONS:-print_stacktrace=1:halt_on_error=1}" \
         "${test_bin}" >>"${test_log}" 2>&1; then
        printf "  %s %-40s %s%s%s\n" \
          "$(badge "${BG_GREEN}" "PASS")" "${test_name}" "${C_MUTED}" "$(fmt_ms $(( $(now_ms) - t_t )))" "${C_RESET}"
        TEST_PASSED=$((TEST_PASSED + 1))
      else
        printf "  %s %-40s %s%s%s\n" \
          "$(badge "${BG_RED}" "FAIL")" "${test_name}" "${C_MUTED}" "$(fmt_ms $(( $(now_ms) - t_t )))" "${C_RESET}"
        print_log_tail "${test_log}" 30
        TEST_FAILED=1
      fi
    done
    rm -rf "${TEST_TMP}"
    if [[ "${TEST_FAILED}" -ne 0 ]]; then
      log_err "Unit tests failed (${TEST_PASSED}/${#TEST_FILES[@]} passed)"
      exit 1
    fi
    log_ok "All ${TEST_PASSED}/${#TEST_FILES[@]} unit test suites passed"
  fi
else
  log_info "Skipped ${C_MUTED}(pass --test or --sanitizers to run tests/test_sofia_*.c)${C_RESET}"
fi

if [[ "${NO_STAGE}" -eq 1 ]]; then
  log_ok "Container pipeline finished in $(fmt_ms $(( $(now_ms) - CONTAINER_START_MS ))) (--no-stage)"
  exit 0
fi

# ------------------------------------------------------------------------------
# Container Step: Stage Binaries & Build Steamshim Launcher
# ------------------------------------------------------------------------------
step_header "Staging Binaries & Steamshim Launcher"
mkdir -p "${INSTALL_DIR}/main" "${INSTALL_DIR}/lib"

cp -f "${BUILD_OUT}/RealRTCW.x86_64"                  "${INSTALL_DIR}/RealRTCW.x86_64"
cp -f "${BUILD_OUT}/renderer_sp_opengl1_x86_64.so"    "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
cp -f "${BUILD_OUT}/renderer_sp_opengl2_x86_64.so"    "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
cp -f "${BUILD_OUT}/main/cgame.sp.x86_64.so"          "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/qagame.sp.x86_64.so"         "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
cp -f "${BUILD_OUT}/main/ui.sp.x86_64.so"             "${INSTALL_DIR}/main/ui.sp.x86_64.so"
chmod +x "${INSTALL_DIR}/RealRTCW.x86_64"
log_ok "Staged RealRTCW.x86_64, renderers (GL1/GL2), cgame, qagame, ui"

LAUNCHER_CMD=(
  "${CC_CMD[@]}" -O3 "${CPU_FLAGS[@]}" -fno-semantic-interposition -fno-plt -fuse-ld=mold
  -Wl,--disable-new-dtags -Wl,-rpath,'$ORIGIN/lib'
  "${SCRIPT_DIR}/code/steamshim/launcher/steamshim_parent_linux.c"
  -o "${INSTALL_DIR}/launcher" -ldl
)
if [[ "${GEN_COMPILE_DB}" -eq 1 ]]; then
  run_with_progress "Building native Steamshim launcher (+ bear)" generic 0 \
    bear --append --output "${SCRIPT_DIR}/compile_commands.json" -- "${LAUNCHER_CMD[@]}"
else
  run_with_progress "Building native Steamshim launcher" generic 0 \
    "${LAUNCHER_CMD[@]}"
fi
chmod +x "${INSTALL_DIR}/launcher"

if [[ ! -f "${INSTALL_DIR}/lib/libsteam_api.so" ]]; then
  if [[ -f "${STEAM_API_SRC}" ]]; then
    cp -Lf "${STEAM_API_SRC}" "${INSTALL_DIR}/lib/libsteam_api.so"
    chmod +x "${INSTALL_DIR}/lib/libsteam_api.so"
    log_ok "Copied libsteam_api.so from fallback source"
  else
    log_warn "libsteam_api.so missing (launcher will fall back to offline mode)"
  fi
else
  log_ok "Preserved existing lib/libsteam_api.so"
fi

# ------------------------------------------------------------------------------
# Container Step: Bundle Non-System Shared Libraries & Patch DT_RPATH
# ------------------------------------------------------------------------------
step_header "Bundling Shared Libraries & Patching RPATHs"

# Prune stale bundled .so files (preserving libsteam_api.so)
PRUNED=0
for old_so in "${INSTALL_DIR}/lib/"*.so*; do
  if [[ "$(basename "${old_so}")" != "libsteam_api.so" ]]; then
    rm -f "${old_so}"
    PRUNED=$((PRUNED + 1))
  fi
done
if (( PRUNED > 0 )); then
  log_info "Pruned ${PRUNED} stale libraries from lib/"
fi

is_excluded_lib() {
  case "$1" in
    libc.so*|libm.so*|libdl.so*|libpthread.so*|librt.so*|libresolv.so*|libutil.so*|ld-linux*|linux-vdso*) return 0 ;;
    libstdc++.so*|libgcc_s.so*|libgomp.so*) return 0 ;;
    libvulkan.so*|libGL*.so*|libEGL*.so*|libGLX*.so*|libGLdispatch*.so*|libgbm*.so*|libdrm*.so*) return 0 ;;
    libwayland*.so*|libX11*.so*|libxcb*.so*|libXext*.so*|libXau*.so*|libXdmcp*.so*|libXfixes*.so*|libXrandr*.so*|libXrender*.so*|libXcursor*.so*|libXi*.so*|libXinerama*.so*|libXss*.so*) return 0 ;;
    libasound*.so*|libpipewire*.so*|libpulse*.so*|libdbus*.so*) return 0 ;;
    *) return 1 ;;
  esac
}

declare -A SEEN_LIBS
SEEN_LIBS["libsteam_api.so"]=1

QUEUE=(
  "${INSTALL_DIR}/launcher"
  "${INSTALL_DIR}/RealRTCW.x86_64"
  "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so"
  "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so"
  "${INSTALL_DIR}/main/cgame.sp.x86_64.so"
  "${INSTALL_DIR}/main/qagame.sp.x86_64.so"
  "${INSTALL_DIR}/main/ui.sp.x86_64.so"
)

# Explicitly bundle libopenal.so.1 (loaded via dlopen under USE_OPENAL_DLOPEN)
OPENAL_SRC="$(ldconfig -p 2>/dev/null | awk '/^[[:space:]]*libopenal\.so\.1[[:space:]].*x86-64/ && !found {print $NF; found=1}' || true)"
if [[ -z "${OPENAL_SRC}" && -f /usr/lib64/libopenal.so.1 ]]; then
  OPENAL_SRC="/usr/lib64/libopenal.so.1"
fi

BUNDLED_COUNT=0
BUNDLED_BYTES=0
if [[ -n "${OPENAL_SRC}" && -f "${OPENAL_SRC}" ]]; then
  cp -Lf "${OPENAL_SRC}" "${INSTALL_DIR}/lib/libopenal.so.1"
  chmod +x "${INSTALL_DIR}/lib/libopenal.so.1"
  SEEN_LIBS["libopenal.so.1"]=1
  QUEUE+=("${INSTALL_DIR}/lib/libopenal.so.1")
  BUNDLED_COUNT=$((BUNDLED_COUNT + 1))
  BUNDLED_BYTES=$(( BUNDLED_BYTES + $(stat -c%s "${INSTALL_DIR}/lib/libopenal.so.1" 2>/dev/null || echo 0) ))
  log_ok "Explicitly bundled dlopen library: ${C_WHITE}libopenal.so.1${C_RESET}"
else
  log_warn "Could not locate libopenal.so.1 inside container"
fi

idx=0
while [[ ${idx} -lt ${#QUEUE[@]} ]]; do
  target="${QUEUE[${idx}]}"
  idx=$((idx + 1))
  while IFS= read -r line; do
    if [[ "${line}" =~ ^[[:space:]]*([^[:space:]]+)[[:space:]]*=\>[[:space:]]*([^[:space:]]+) ]]; then
      libname="${BASH_REMATCH[1]}"
      libpath="${BASH_REMATCH[2]}"
      if [[ -f "${libpath}" ]] && ! is_excluded_lib "${libname}"; then
        if [[ -z "${SEEN_LIBS[${libname}]:-}" ]]; then
          SEEN_LIBS["${libname}"]=1
          dest="${INSTALL_DIR}/lib/${libname}"
          cp -Lf "${libpath}" "${dest}"
          chmod +x "${dest}"
          QUEUE+=("${dest}")
          BUNDLED_COUNT=$((BUNDLED_COUNT + 1))
          BUNDLED_BYTES=$(( BUNDLED_BYTES + $(stat -c%s "${dest}" 2>/dev/null || echo 0) ))
        fi
      fi
    fi
  done < <(ldd "${target}" 2>/dev/null || true)
done
log_ok "Bundled ${C_WHITE}${BUNDLED_COUNT}${C_RESET} shared libraries into lib/ ${C_MUTED}($(human_size "${BUNDLED_BYTES}"))${C_RESET}"

# Force DT_RPATH (--force-rpath) so $ORIGIN/lib takes priority over Steam's LD_LIBRARY_PATH
PATCH_TARGETS=(
  "${INSTALL_DIR}/launcher:\$ORIGIN/lib"
  "${INSTALL_DIR}/RealRTCW.x86_64:\$ORIGIN/lib"
  "${INSTALL_DIR}/renderer_sp_opengl1_x86_64.so:\$ORIGIN/lib"
  "${INSTALL_DIR}/renderer_sp_opengl2_x86_64.so:\$ORIGIN/lib"
)
for so in "${INSTALL_DIR}/main/"*.sp.x86_64.so; do
  PATCH_TARGETS+=("${so}:\$ORIGIN/../lib")
done
for so in "${INSTALL_DIR}/lib/"*.so*; do
  [[ -f "${so}" ]] && PATCH_TARGETS+=("${so}:\$ORIGIN")
done

p_total="${#PATCH_TARGETS[@]}"
p_idx=0
for entry in "${PATCH_TARGETS[@]}"; do
  p_path="${entry%:*}"
  p_rpath="${entry##*:}"
  patchelf --force-rpath --set-rpath "${p_rpath}" "${p_path}"
  p_idx=$((p_idx + 1))
  if [[ "${IS_ANIM}" -eq 1 && "${p_total}" -gt 0 ]]; then
    p_pct=$(( p_idx * 100 / p_total ))
    build_bar "${p_pct}" 20
    printf "\r\033[K  %s%s%s Patching DT_RPATH  %s  %3d%%  %s(%d/%d) %s%s" \
      "${C_CYAN}" "${GL_ARROW}" "${C_RESET}" \
      "${_BAR}" "${p_pct}" \
      "${C_MUTED}" "${p_idx}" "${p_total}" "$(basename "${p_path}")" "${C_RESET}"
  fi
done
[[ "${IS_ANIM}" -eq 1 ]] && printf '\r\033[K'
log_ok "Patched DT_RPATH across ${p_total} binaries and bundled libraries"

log_ok "Container build & staging finished in ${C_WHITE}$(fmt_ms $(( $(now_ms) - CONTAINER_START_MS )))${C_RESET}"