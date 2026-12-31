# fish completion for cuptime(1)
#
# Note: Compatibility aliases (--last, --colour, --tsince, --tuntil) are
# intentionally omitted from completion suggestions to avoid cluttering menus.

complete -c cuptime -f

complete -c cuptime -s C -l compat    -d 'Output summary in 1:1 tuptime-compatible format'
complete -c cuptime -s t -l table     -d 'Print all boot records as a formatted table'
complete -c cuptime -s l -l list      -d 'Print all boot records as a chronological list'
complete -c cuptime -s c -l csv       -d 'Output all boot records as CSV'
complete -c cuptime -s j -l json      -d 'Output summary and boot records as JSON'
complete -c cuptime -s 1 -l oneline   -d 'Output a compact single-line summary'
complete -c cuptime -s F -l format    -x -a 'default compat table list csv json oneline' -d 'Select output format'
complete -c cuptime -s D -l delimiter -x -a ', ; tab'                             -d 'CSV field delimiter'
complete -c cuptime -s o -l order     -x -a 's startup u uptime d downtime e end' -d 'Sort records by field'
complete -c cuptime -s r -l reverse   -d 'Reverse output order (newest entries first)'
complete -c cuptime -s n -l limit     -x -a '5 10 20 50 100'                      -d 'Show only the last N boot records'
complete -c cuptime      -l color     -x -a 'auto always never'                   -d 'Colorize output'
complete -c cuptime      -l since     -x -a '1h 24h 7d 2w 1M 6M 1y'               -d 'Filter records starting at timestamp/date'
complete -c cuptime      -l until     -x -a '1h 24h 7d 2w 1M 6M 1y'               -d 'Filter records up to timestamp/date'
complete -c cuptime      -l end       -x -a 'ok bad run'                          -d 'Filter by shutdown status'
complete -c cuptime -s e -l dec       -x -a '0 1 2 3 4 6 12'                      -d 'Decimal places for percentages (0-12)'
complete -c cuptime -s s -l seconds   -d 'Display durations and timestamps as raw seconds'
complete -c cuptime -s p -l power     -d 'Include active (running) and sleeping breakdown'
complete -c cuptime -s k -l kernel    -d 'Include kernel information'
complete -c cuptime -s b -l bootid    -d 'Include kernel boot UUIDs'
complete -c cuptime -s f -l file      -r -F                                       -d 'Database file path'
complete -c cuptime -s x -l silent    -d 'Update database silently without output'
complete -c cuptime -s g -l graceful  -d 'Record a clean shutdown'
complete -c cuptime -s v -l version   -d 'Show version information'
complete -c cuptime -s h -l help      -d 'Show help message'
