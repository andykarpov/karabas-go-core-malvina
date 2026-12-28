# О70.3 o70ftp: the server's folder (core.sh, run.sh: sourced)
ftp_tree() {
	mkdir -p "$1/sub/deep" "$1/sub/empty"
	printf 'privet\n' > "$1/Привет мир.txt"
	printf 'misto\n' > "$1/sub/Місто.txt"
	printf 'The first line here.\n' > "$1/readme.txt"
	printf 'x' > "$1/sub/one"
	ln -s readme.txt "$1/link"
	head -c 5000 /dev/urandom > "$1/sub/deep/x y.bin"
	head -c 200000 /dev/urandom > "$1/big.bin"
	printf 'z' > "$1/z"
	TZ=UTC find "$1" -depth -exec touch -h -d @1672628646 {} +
}
