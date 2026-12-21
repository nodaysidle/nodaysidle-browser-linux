# Fish completions for nodaysidle-browser.
#
# The browser accepts URLs or local files (resolved like the address bar), so
# fish's default file completion stays available.

# Options
complete -c nodaysidle-browser -l app -r -d 'Open a web app window'
complete -c nodaysidle-browser -l new-window -d 'Open a new browser window'
complete -c nodaysidle-browser -l private -d 'Open a private window'
complete -c nodaysidle-browser -l incognito -d 'Open a private window (same as --private)'
complete -c nodaysidle-browser -l private-window -d 'Open a private window (same as --private)'
complete -c nodaysidle-browser -s h -l help -d 'Show the options and exit'
complete -c nodaysidle-browser -s v -l version -d 'Show the version and exit'

# Common schemes and pages, offered in addition to the file completion.
complete -c nodaysidle-browser -a 'about:blank' -d 'Blank page'
complete -c nodaysidle-browser -a 'https://' -d 'HTTPS URL'
complete -c nodaysidle-browser -a 'http://' -d 'HTTP URL'
complete -c nodaysidle-browser -a 'file://' -d 'Local file URL'
