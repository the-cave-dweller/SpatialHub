/* spiky balls: what is behind them when they cover the screen. They are solids (spikyballs.mesh, tools/screensaver_solids.py), which the program draws over it (solids.h) */
vec3 ground() { return sky(vec3(0.014, 0.008, 0.020), vec3(0.060, 0.036, 0.080)); }
void draw() {}
