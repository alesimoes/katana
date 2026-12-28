cat > build.sh <<'EOF'
#!/bin/sh
set -e
cd "$(dirname "$0")"
mkdir -p dist
gcc -O2 -Wall -o dist/greet-x86_64 greet.c
aarch64-linux-gnu-gcc -O2 -Wall -static -o dist/greet-arm64 greet.c
EOF
sh build.sh
