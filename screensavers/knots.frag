/* knots: what is behind them when they cover the screen. They are solids (knots.mesh, tools/screensaver_solids.py), which the program draws over it (solids.h) */
vec3 ground() { return sky(vec3(0.006, 0.016, 0.014), vec3(0.030, 0.070, 0.062)); }
void draw() {}
