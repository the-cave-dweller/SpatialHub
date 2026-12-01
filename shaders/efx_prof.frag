#version 450
/* efx_prof.frag — (v1.18) the depth the ReShade effects read (efectos_vk.cpp), in two passes.

   The 3D's map is 8-bit nearness (255 = near), and the effects expect a game's depth buffer. MEASURED on 28 Nov on a
   Cyberpunk frame at 3840x2160 with its network map, passing it as it is (stretched) and with ReShade's far plane at 1:
     - DisplayDepth: the normals in contour lines all over the frame (each 1/255 jump is a step);
     - GloomAO: touches 62 % of the frame and draws those same curves on the street;
     - MXAO and qUINT_mxao: touch 1.3 % (only the hand, the nearest thing): with the positions in a world from 0 to 1 its
       radius (2.5 units) covers everything and they darken nothing.
   The input is the 3D's map or, with the viewer's fine edges and the source at screen size, its depth already refined
   (uFino's in weave.frag: the map's edge placed on the image's edge, in two bytes), which arrives one frame late because
   the effects run before the refining.
   Here:
     modo 0 (horizontal) and modo 1 (vertical): a smoothing that only joins what is a few levels away (the steps of one
       plane) and leaves the edges (jumps of more than 16 levels), and which in the end does not move the value more than
       one level: it removes the terraces without shifting anything;
     at the end of modo 1: nearness goes to distance (z = cerca / nearness, the nearest at `cerca` units and the sky on the
       far plane) and from there to what a game with reversed Z would store, which is what ReShade.fxh undoes with
       RESHADE_DEPTH_INPUT_IS_REVERSED = 1 and RESHADE_DEPTH_LINEARIZATION_FAR_PLANE = 1000 (the defaults):
       GetLinearizedDepth returns z / far, as in a game. */
layout(location = 0) in vec2 fuv;
layout(location = 0) out vec4 sale;

layout(set = 0, binding = 0) uniform sampler2D ent;

layout(push_constant) uniform Push {
    vec2 paso;     /* one input pixel, in the pass's direction */
    float modo;    /* 0 = horizontal from the stretched map · 1 = vertical and to game depth */
    float nivel;   /* one step of the map: 1/255 */
    float cerca;   /* how many units away the nearest is (nearness 1) */
    float lejos;   /* the far plane: RESHADE_DEPTH_LINEARIZATION_FAR_PLANE */
    float dos;     /* 1 = the input is the 3D's refined depth, in two bytes (r + g/255: uFino in weave.frag) */
} pc;

const int RADIO = 12;
const float SIGMA2 = 2.0 * 6.0 * 6.0;

/* how much a neighbour counts according to how far it is from the centre: whole up to 8 levels, nothing from 16. Wide on
   purpose: with a narrow window (2.5 to 6 was tried) the average of a steep ramp goes back to the centre's value and the
   staircase stays (MEASURED: the nearby street still had stripes in MXAO). Real edges jump more than 16 */
float parecido(float d) { return 1.0 - smoothstep(8.0 * pc.nivel, 16.0 * pc.nivel, abs(d)); }

/* the nearness of modo 0's input (1 = near). The linear stretch before it is also valid for the two bytes: the sum
   r + g/255 is linear in both */
float cercaniaEn(vec2 uv)
{
    vec2 t = texture(ent, uv).rg;
    return pc.dos > 0.5 ? t.r + t.g / 255.0 : t.r;
}

void main()
{
    if (pc.modo < 0.5) {
        float c = cercaniaEn(fuv);
        float s = 0.0, n = 0.0;
        for (int k = -RADIO; k <= RADIO; k++) {
            float v = cercaniaEn(fuv + pc.paso * float(k));
            float w = exp(-float(k * k) / SIGMA2) * parecido(v - c);
            s += v * w;
            n += w;
        }
        sale = vec4(s / n, c, 0.0, 1.0);   /* r = smoothed horizontally · g = the original */
        return;
    }
    vec2 c = texture(ent, fuv).rg;
    float s = 0.0, n = 0.0;
    for (int k = -RADIO; k <= RADIO; k++) {
        vec2 v = texture(ent, fuv + pc.paso * float(k)).rg;
        float w = exp(-float(k * k) / SIGMA2) * parecido(v.g - c.g);
        s += v.r * w;
        n += w;
    }
    float cercania = clamp(c.g + clamp(s / n - c.g, -pc.nivel, pc.nivel), 0.0, 1.0);
    float z = pc.cerca / max(cercania, pc.cerca / pc.lejos);
    /* reversed Z with the near plane at 1 (ReShade.fxh's N): it stores 1 - d, with d = z·F / (F + z·(F - 1)) */
    float r = (pc.lejos - z) / (pc.lejos + z * (pc.lejos - 1.0));
    sale = vec4(r, cercania, 0.0, 1.0);
}
