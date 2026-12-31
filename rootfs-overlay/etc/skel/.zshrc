# MutaraOS Zsh Configuration - NyArch-Inspired Rounded Pill Prompt & Kitty Graphics Shell
setopt PROMPT_SUBST
setopt HIST_IGNORE_DUPS
setopt HIST_REDUCE_BLANKS
setopt SHARE_HISTORY
setopt AUTO_CD
setopt INTERACTIVE_COMMENTS

HISTFILE="${HOME}/.zsh_history"
HISTSIZE=10000
SAVEHIST=10000

mkdir -p "${HOME}/.cache"
zmodload zsh/datetime 2>/dev/null || true
autoload -Uz compinit vcs_info
compinit -d "${HOME}/.cache/zcompdump" 2>/dev/null || compinit
zstyle ':completion:*' menu select
zstyle ':completion:*' matcher-list 'm:{a-zA-Z}={A-Za-z}'
zstyle ':vcs_info:*' enable git
zstyle ':vcs_info:git:*' formats ' %K{#182235}%F{#38BDF8} git:%b %f%k'

typeset -g _mutara_cmd_start=""
typeset -g _mutara_cmd_dur=""

preexec() {
  _mutara_cmd_start="${EPOCHREALTIME:-}"
}

precmd() {
  local last_rc=$?
  vcs_info
  _mutara_cmd_dur=""
  if [[ -n "${_mutara_cmd_start}" && -n "${EPOCHREALTIME:-}" ]]; then
    local elapsed=$(( EPOCHREALTIME - _mutara_cmd_start ))
    _mutara_cmd_start=""
    if (( elapsed >= 1.0 )); then
      printf -v _mutara_cmd_dur ' %%K{#182235}%%F{#FBBF24} %.1fs %%f%%k' "${elapsed}"
    fi
  fi
  if (( last_rc != 0 )); then
    _mutara_rc_pill=" %K{#7F1D1D}%F{#FCA5A5} exit ${last_rc} %f%k"
    _mutara_arrow="%F{#EF4444}>%f"
  else
    _mutara_rc_pill=""
    _mutara_arrow="%F{#38BDF8}>%f"
  fi
}

bindkey -e
bindkey '^[[1;5C' forward-word
bindkey '^[[1;5D' backward-word
bindkey '^[[H' beginning-of-line
bindkey '^[[F' end-of-line
bindkey '^[[1~' beginning-of-line
bindkey '^[[4~' end-of-line
bindkey '^[OH' beginning-of-line
bindkey '^[OF' end-of-line
bindkey '^[[3~' delete-char
bindkey '^H' backward-kill-word
bindkey '^[[3;5~' kill-word

# NyArch-style 2-line Rounded Slate/Electric-Blue/Cyan Pill Prompt (100% pure JetBrains Mono safe)
if [[ "${EUID}" -eq 0 ]]; then
  PROMPT='%F{#EF4444}╭─%f%K{#7F1D1D}%B%F{#FECACA} root@%m %f%b%k %K{#1E293B}%B%F{#F8FAFC} %~ %f%b%k${vcs_info_msg_0_}${_mutara_rc_pill}${_mutara_cmd_dur}
%F{#EF4444}╰─%f%B%F{#EF4444}#%f%b '
else
  PROMPT='%F{#3B82F6}╭─%f%K{#182235}%B%F{#38BDF8} %n %f%b%k%K{#2563EB}%B%F{#F8FAFC} %~ %f%b%k${vcs_info_msg_0_}${_mutara_rc_pill}${_mutara_cmd_dur}
%F{#3B82F6}╰─%f%B${_mutara_arrow}%b '
fi
RPROMPT='%F{#64748B}[%D{%H:%M}]%f'

alias ls='ls --color=auto'
alias ll='ls -alF --color=auto'
alias la='ls -A --color=auto'
alias grep='grep --color=auto'

mutara_fastfetch() {
  local _ff_png=""
  if [[ "${TERM:-}" == "xterm-kitty" ]]; then
    local _kver=""
    _kver="$(kitty --version 2>/dev/null || true)"
    if [[ "${_kver}" == "kitty 0.21."* ]]; then
      for _cand in \
        "${HOME}/.local/share/mutara/branding/mutara-fastfetch-kitty021.png" \
        "/usr/share/mutara/branding/mutara-fastfetch-kitty021.png"; do
        [[ -f "${_cand}" ]] && { _ff_png="${_cand}"; break; }
      done
    fi
    if [[ -z "${_ff_png}" ]]; then
      for _cand in \
        "${HOME}/.local/share/mutara/branding/mutara-fastfetch.png" \
        "/usr/share/mutara/branding/mutara-fastfetch.png"; do
        [[ -f "${_cand}" ]] && { _ff_png="${_cand}"; break; }
      done
    fi
  fi
  if [[ -n "${_ff_png}" ]]; then
    command fastfetch --logo-type kitty-direct --logo "${_ff_png}" --logo-width 20 --logo-padding-top 1 --logo-padding-left 1 --logo-padding-right 3 "$@"
  else
    command fastfetch --logo /etc/fastfetch/mutara-logo.txt --logo-color-1 blue --logo-color-2 cyan "$@"
  fi
}
alias fastfetch='mutara_fastfetch'
alias ff='mutara_fastfetch'

if [[ -f /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh ]]; then
  source /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh
  ZSH_AUTOSUGGEST_HIGHLIGHT_STYLE='fg=242'
fi
if [[ -f /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh ]]; then
  source /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh
fi

# Show compact NyArch-style system card once when opening an interactive Kitty terminal
if [[ -o interactive && -t 1 && "${TERM:-}" == "xterm-kitty" && "${SHLVL:-1}" -le 2 && -z "${MUTARA_NO_GREETING:-}" && -z "${VSCODE_PID:-}" ]]; then
  command -v fastfetch >/dev/null 2>&1 && mutara_fastfetch
fi
