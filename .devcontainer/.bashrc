# .bashrc - installed as /root/.bashrc in the dev container.

# Source global definitions
if [ -f /etc/bashrc ]; then
    . /etc/bashrc
elif [ -f /etc/bash.bashrc ]; then
    . /etc/bash.bashrc
fi

# ESP-IDF environment (idf.py, toolchains, Python)
if [ -f /opt/esp/idf/export.sh ]; then
    . /opt/esp/idf/export.sh > /dev/null 2>&1
fi

# The prompt below is only useful in interactive shells.
case $- in
    *i*) ;;
    *) return ;;
esac

# User specific aliases and functions

execution_meas() {
    local elapsed=0
    if [ -n "$COMMAND_START_TIME" ]; then
        elapsed=$((EPOCHSECONDS - COMMAND_START_TIME))
    fi
    printf '%sh:%sm:%ss' "$((elapsed / 3600))" "$((elapsed % 3600 / 60))" "$((elapsed % 60))"
}

parse_git_branch() {
    local branch
    branch=$(git branch --show-current 2>/dev/null)
    if [ -n "$branch" ]; then
        echo "($branch)"
    fi
}

update_prompt() {
    PS1_CMD1=$(parse_git_branch)
    PS1_CMD2=$(execution_meas)
    # Reset here: an unset inside $(...) would only affect the subshell.
    unset COMMAND_START_TIME
}

PROMPT_COMMAND+=(update_prompt)

# Bash expands PS0 once per entered command line, just before running it.
# The zero-length substring records the start time and prints nothing; its source
# variable must be set, otherwise Bash skips the arithmetic.
PS0_MARK=x
PS0='${PS0_MARK:$((COMMAND_START_TIME = EPOCHSECONDS, 0)):0}'

PS1='\[\e[96m\][\!:\#](${PS1_CMD2})\n'
PS1+='[\t][\[\e[38;5;202m\]\u\[\e[0m\]\[\e[38;5;46m\]@\[\e[0m\]\[\e[38;5;219m\]\h\[\e[0m\]\[\e[96m\]]: '
PS1+='\[\e[38;5;35m\]\w\[\e[0m\] \[\e[38;5;54m\]${PS1_CMD1}\[\e[0m\]\n'
PS1+='\[\e[96m\]\\$>\[\e[0m\] '
