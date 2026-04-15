# bash completion for copysend

_copysend()
{
	local cur prev words cword
	_init_completion || return

	if [[ $cur == -* ]]; then
		COMPREPLY=($(compgen -W '--cancel --ignore --notify --expr --dump --key --selection-request --blanklines --sys-window --raw --verbose --quiet --help --version' -- "$cur"))
		return
	fi

	_filedir
}

complete -F _copysend copysend
