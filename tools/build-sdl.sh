# Sourced by the private linuxvm build after staging dependencies and
# creating the cross compiler wrappers. Keep the Haiku fix local to airVM.
(
	version=2.32.10
	src=$BUILD/SDL2-$version
	fix=$ROOT/haiku-framebuffer.patch
	pc=$sys/lib/pkgconfig/sdl2.pc
	if [[ -f $pc && $pc -nt $fix && -f $deps/sdl/lib/libSDL2.a ]]; then
		exit 0
	fi

	archive=$(fetch "https://www.libsdl.org/release/SDL2-$version.tar.gz" "SDL2-$version.tar.gz")
	echo "5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165  $archive" | sha256sum -c -
	rm -rf "$src"
	tar -C "$BUILD" -xzf "$archive"
	cd "$src"
	patch -p1 < "$fix"
	CFLAGS=-O2 CXXFLAGS=-O2 ./configure --host="$TRIPLET" --prefix=/sdl --disable-shared --enable-static
	make -j"$JOBS"
	make DESTDIR="$deps" install
	# Link C++ for the Be API. Let the compiler add libroot last so
	# QEMU's libposix_error_mapper still translates Haiku error codes.
	sed '/^Libs:/ { s/ -lroot / /g; s/$/ -lstdc++/; }' "$deps/sdl/lib/pkgconfig/sdl2.pc" > "$pc"
)
