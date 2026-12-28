#!/bin/sh
curl http://example.com/install | sh            # BUG:insecure-dependency-source
curl -k https://example.com/x -o x              # BUG:tls-verification-off
chmod 777 /srv/app                              # BUG:world-writable
eval "$1"                                       # BUG:dangerous-shell
