/* camera.cpp — (Windows, M8 of docs/PORT-WINDOWS.md) camera.h's lists without a camera opened: no webcams listed yet (Media
   Foundation's enumeration comes with head tracking on Windows), so «Detalle donde miras» and the camera rows show none. */
#include "camera.h"

std::vector<Camera::Webcam> Camera::webcams() { return {}; }
std::string Camera::webcamByName(const std::string &) { return {}; }
