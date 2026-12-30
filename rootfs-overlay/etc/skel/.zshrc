# MutaraOS Zsh Configuration - Slate & Electric Blue Interactive Shell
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
autoload -Uz compinit vcs_info
compinit -d "${HOME}/.cache/zcompdump" 2>/dev/null || compinit
zstyle ':completion:*' menu select
zstyle ':completion:*' matcher-list 'm:{a-zA-Z}={A-Za-z}'
zstyle ':vcs_info:*' enable git
zstyle ':vcs_info:git:*' formats ' (%F{44}%b%f)'

precmd() {
  vcs_info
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

# Mutara Design Tokens: Electric Blue (#3B82F6 -> ANSI 39) & Cyan (#06B6D4 -> ANSI 44)
if [[ "${EUID}" -eq 0 ]]; then
  PROMPT='%F{196}┌──(%B%F{203}%n@%m%b%F{196})-[%B%F{255}%~%b%F{196}]${vcs_info_msg_0_}%(?.. %F{196}[exit %?]%f)%f
%F{196}└─%B%F{203}#%b%f '
else
  PROMPT='%F{39}┌──(%B%F{44}%n@%m%b%F{39})-[%B%F{255}%~%b%F{39}]${vcs_info_msg_0_}%(?.. %F{203}[exit %?]%f)%f
%F{39}└─%B%F{39}$%b%f '
fi

alias ls='ls --color=auto'
alias ll='ls -alF --color=auto'
alias la='ls -A --color=auto'
alias grep='grep --color=auto'

mutara_fastfetch() {
  if [[ "${TERM:-}" == "xterm-kitty" && -f /usr/share/mutara/branding/mutara-fastfetch.png ]]; then
    command fastfetch --logo-type kitty --logo /usr/share/mutara/branding/mutara-fastfetch.png --logo-width 28 "$@"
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
