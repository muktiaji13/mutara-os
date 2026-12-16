# MutaraOS Zsh Configuration — Kali-Inspired 2-Line Prompt in Electric Blue & Cyan
setopt PROMPT_SUBST
setopt HIST_IGNORE_DUPS
setopt SHARE_HISTORY
setopt AUTO_CD
setopt INTERACTIVE_COMMENTS

HISTFILE="${HOME}/.zsh_history"
HISTSIZE=10000
SAVEHIST=10000

autoload -Uz compinit
compinit -d "${HOME}/.cache/zcompdump" 2>/dev/null || compinit

bindkey -e
bindkey '^[[1;5C' forward-word
bindkey '^[[1;5D' backward-word
bindkey '^[[3~' delete-char

# Mutara Design Tokens: Electric Blue (#3B82F6 -> ANSI 75/39) & Cyan (#06B6D4 -> ANSI 44)
if [[ "${EUID}" -eq 0 ]]; then
  PROMPT='%F{196}┌──(%B%F{203}%n@%m%b%F{196})-[%B%F{255}%~%b%F{196}]%f
%F{196}└─%B%F{203}#%b%f '
else
  PROMPT='%F{39}┌──(%B%F{44}%n@%m%b%F{39})-[%B%F{255}%~%b%F{39}]%f
%F{39}└─%B%F{39}$%b%f '
fi

alias ls='ls --color=auto'
alias ll='ls -alF --color=auto'
alias la='ls -A --color=auto'
alias grep='grep --color=auto'
alias fastfetch='fastfetch --logo /etc/fastfetch/mutara-logo.txt --logo-color-1 blue --logo-color-2 cyan'
alias ff='fastfetch'

if [[ -f /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh ]]; then
  source /usr/share/zsh-autosuggestions/zsh-autosuggestions.zsh
  ZSH_AUTOSUGGEST_HIGHLIGHT_STYLE='fg=242'
fi
if [[ -f /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh ]]; then
  source /usr/share/zsh-syntax-highlighting/zsh-syntax-highlighting.zsh
fi
