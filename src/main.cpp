#include "Window.h"

#include <Alert.h>
#include <Application.h>
#include <Directory.h>
#include <FindDirectory.h>
#include <Path.h>

#include <signal.h>
#include <stdlib.h>

int
main()
{
	signal(SIGPIPE, SIG_IGN);
	// SDL otherwise goes through software OpenGL even with QEMU gl=off.
	// Its Haiku relative-mode handler also assumes an OpenGL view exists.
	setenv("SDL_FRAMEBUFFER_ACCELERATION", "0", 1);
	setenv("SDL_RENDER_DRIVER", "software", 1);
	BApplication app("application/x-vnd.airos-airVM");
	BPath root, settings;
	if (find_directory(B_USER_DIRECTORY, &root) != B_OK
		|| find_directory(B_USER_SETTINGS_DIRECTORY, &settings) != B_OK
		|| settings.Append("airVM") != B_OK || root.Append("airVM") != B_OK
		|| create_directory(root.Path(), 0700) != B_OK) {
		(new BAlert("airVM", "Could not open the airVM folder in your home directory.",
			"Quit"))->Go();
		return 1;
	}
	(new Library(root.Path(), settings.Path()))->Show();
	app.Run();
	return 0;
}
