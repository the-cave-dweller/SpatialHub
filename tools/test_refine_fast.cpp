// Off-screen differential coverage for shallow gradients, sharp edges and layer pushes.
// c++ -O2 -std=c++17 tools/test_refine_fast.cpp -lplacebo -lpng -o /tmp/refine
// /tmp/refine DEVICE REFERENCE.frag shaders/weave.frag
#define main stereo_main
#include "test_stereo_pace.cpp"
#undef main

int main(int argc, char **argv) try {
    require(argc == 4, "test_refine_fast DEVICE REFERENCE.frag CANDIDATE.frag");
    Image src, map;
    synthetic(src,map);
    // Preserve the generated sharp edges in the upper half. In the lower half
    // exercise shallow transitions around the focal plane and across the limits.
    for (int y = map.height / 2; y < map.height; ++y)
        for (int x=0; x < map.width; ++x)
            map.rgba[4*(y*map.width+x)] = (x + y / 3 + ((x/20)%3)*36) % 256;
    addGuide(src,map);
    Fixture f(argv[1],argv+2,src,map);
    int cases = 0;
    for (float mode : {1.f,1.5f,2.f,3.f,4.f,4.5f,5.f}) {
        for (Vec4 push : {Vec4{1,1,0,0},Vec4{.75f,1.75f,-3,4},Vec4{1,1,8,-8}}) {
            for (float gain : {0.f, 28.2f, 170.f, 170.1f}) {
                auto u = parameters(src.width,src.height);
                u.tun[3] = {1,gain/src.width,.40f,3};
                u.tun[6] = push;
                u.tun[7][3] = gain < 170.1f ? 1.f : 0.f;
                u.tun[9][2] = 0;
                u.tun[9][3] = mode;
                for (int i : {0,1}) f.draw(i,u,f.fine[i]);
                auto a=f.read(f.fine[0]), b=f.read(f.fine[1]);
                require(a==b, "refinement mismatch at case "+std::to_string(cases));
                require(a.size()==4ull*src.width*src.height && std::any_of(a.begin(),a.end(),[](auto x){return x!=0;}), "empty output");
                ++cases;
            }
        }
    }
    std::cout << cases << " cases, " << cases*src.width*src.height << " pixels identical" << std::endl;
    return 0;
} catch (const std::exception &e) {
    std::cerr << e.what() << '\n';
    return 1;
}
