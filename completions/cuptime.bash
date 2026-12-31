# bash completion for cuptime(1)
#
# Note: Compatibility aliases (--last, --colour, --tsince, --tuntil) are
# intentionally omitted from flag suggestions to avoid cluttering menus.

_cuptime()
{
	local cur prev words cword
	_init_completion -n = || return

	case "$prev" in
		-F|--format)
			COMPREPLY=($(compgen -W "default compat table list csv json oneline" -- "$cur"))
			return
			;;
		-D|--delimiter)
			COMPREPLY=($(compgen -W ", ; tab" -- "$cur"))
			return
			;;
		-o|--order)
			COMPREPLY=($(compgen -W "s startup u uptime d downtime e end" -- "${cur}"))
			return 0
			;;
		-n|--limit|--last)
			COMPREPLY=($(compgen -W "5 10 20 50 100" -- "$cur"))
			return
			;;
		--color|--colour)
			COMPREPLY=($(compgen -W "auto always never" -- "$cur"))
			return
			;;
		--since|--until|--tsince|--tuntil)
			COMPREPLY=($(compgen -W "1h 24h 7d 2w 1M 6M 1y" -- "$cur"))
			return
			;;
		--end)
			COMPREPLY=($(compgen -W "ok bad run" -- "$cur"))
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

	if [[ "$cur" == --color=* || "$cur" == --colour=* ]]; then
		local prefix="${cur%%=*}="
		local val="${cur#*=}"
		COMPREPLY=($(compgen -P "$prefix" -W "auto always never" -- "$val"))
		return
	fi

	if [[ "$cur" == -* ]]; then
		local opts="-C --compat -t --table -l --list -c --csv -j --json -1 --oneline -F --format -D --delimiter -o --order -r --reverse -n --limit --color --since --until --end -e --dec -s --seconds -p --power -k --kernel -b --bootid -f --file -x --silent -g --graceful -v --version -h --help"
		COMPREPLY=($(compgen -W "$opts" -- "$cur"))
	fi
} &&
complete -F _cuptime cuptime
