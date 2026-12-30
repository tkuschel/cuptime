# bash completion for cuptime(1)
_cuptime()
{
	local cur prev words cword
	_init_completion -n = || return

	case "$prev" in
		-F|--format)
			COMPREPLY=($(compgen -W "default compat table list csv json" -- "$cur"))
			return
			;;
		-D|--delimiter)
			COMPREPLY=($(compgen -W ", ; tab" -- "$cur"))
			return
			;;
		--color)
			COMPREPLY=($(compgen -W "auto always never" -- "$cur"))
			return
			;;
		--end)
			COMPREPLY=($(compgen -W "ok bad run" -- "$cur"))
			return
			;;
		--since|--until|--tsince|--tuntil)
			COMPREPLY=($(compgen -W "1h 24h 7d 2w 1M 6M 1y" -- "$cur"))
			return
			;;
		-e|--dec)
			COMPREPLY=($(compgen -W "0 1 2 3 4 6 12" -- "$cur"))
			return
			;;
		-f|--file)
			_filedir
			return
			;;
	esac

	if [[ "$cur" == --color=* ]]; then
		local val="${cur#--color=}"
		COMPREPLY=($(compgen -P "--color=" -W "auto always never" -- "$val"))
		return
	fi

	if [[ "$cur" == -* ]]; then
		local opts="-C --compat -t --table -l --list -c --csv -j --json -F --format -D --delimiter -r --reverse --color --since --until --tsince --tuntil --end -e --dec -s --seconds -p --power -k --kernel -b --bootid -f --file -x --silent -g --graceful -v --version -h --help"
		COMPREPLY=($(compgen -W "$opts" -- "$cur"))
	fi
} &&
complete -F _cuptime cuptime
