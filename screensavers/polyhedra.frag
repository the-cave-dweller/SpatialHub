/* polyhedra: what is behind them when they cover the screen. They are solids (polyhedra.mesh, tools/screensaver_solids.py), which the program draws over it (solids.h) */
vec3 ground() { return sky(vec3(0.006, 0.012, 0.022), vec3(0.030, 0.062, 0.090)); }
void draw() {}
