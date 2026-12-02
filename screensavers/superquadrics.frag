/* superquadrics: what is behind them when they cover the screen. They are solids (superquadrics.mesh, tools/screensaver_solids.py), which the program draws over it (solids.h) */
vec3 ground() { return sky(vec3(0.008, 0.010, 0.026), vec3(0.040, 0.050, 0.100)); }
void draw() {}
