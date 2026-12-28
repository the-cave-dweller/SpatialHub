/**
 * RGB Sharpening
 * Deep thanks and credit go to the ReShade community
 * and CeeJay.dk for laying the groundwork and inspiration for realtime post-processing.
 */

#include "ReShadeUI.fxh"

uniform float COLOR_PRESERVATION <
    ui_type = "slider";
    ui_min = 1.0;
    ui_max = 3.0;
    ui_step = 0.1;
    ui_label = "COLOR PRESERVATION";
    ui_tooltip = "Controls how much the colors of the sharpened image are allowed to deviate from the original colors. Higher values preserve the original colors more (less aggressive, reduces artifacts), lower values allow for stronger color changes (more aggressive, can lead to artifacts)."; // English Tooltip
> = 1.0;

uniform float MAX_SHARPEN_STRENGTH <
    ui_type = "slider";
    ui_min = 0.0;
    ui_max = 1.0;
    ui_step = 0.01;
    ui_label = "MAX SHARPEN STRENGTH";
    ui_tooltip = "Blends the sharpened image with the original image. 0.0 = no sharpening, 1.0 = full sharpening (as defined by RGB/Luma strength and Color Preservation)."; // English Tooltip
> = 0.22;

uniform float rgb_sharpening_strength <
    ui_type = "slider";
    ui_min = 0.0;
    ui_max = 15.0;
    ui_step = 0.1;
    ui_label = "RGB SHARPENING STRENGTH";
    ui_tooltip = "Controls the strength of sharpening for the color channels (Red, Green, Blue). Higher values = stronger sharpening."; // English Tooltip
> = 15.0;

uniform float luma_sharpening_strength <
    ui_type = "slider";
    ui_min = 0.0;
    ui_max = 60.0;
    ui_step = 0.1;
    ui_label = "LUMA SHARPENING STRENGTH";
    ui_tooltip = "Controls the strength of sharpening for the brightness (luminance). Higher values = stronger sharpening."; // English Tooltip
> = 17.2;

uniform float SHARPEN_RADIUS <
    ui_type = "slider";
    ui_min = 0.0;
    ui_max = 2.0;
    ui_step = 0.1;
    ui_label = "SHARPEN RADIUS";
    ui_tooltip = "Determines how far apart pixels are considered for the sharpening calculation (in pixels). A smaller radius affects finer details, a larger radius affects coarser structures. Values between 0.0 and 2.0."; // English Tooltip
> = 0.1;

uniform int DEBUG_VIEW <
    ui_type = "combo";
    ui_label = "DEBUG VIEW";
    ui_tooltip = "Shows different intermediate steps of the shader for debugging and analysis."; // English Tooltip
    ui_items = "Normal Output\0Show Laplacian RGB\0Show Sharp (Pre-Clamp)\0";
> = 0;

uniform bool LOG_SCALE_RGB <  // Renamed to LOG_SCALE_RGB
    ui_label = "LOGARITHMIC SCALE (RGB)"; // Updated label
    ui_tooltip = "Uses a logarithmic scale for the RGB Sharpening Strength slider. This allows for finer control at low values and coarser control at high values."; // English Tooltip, no "Laplacian"
> = false;


#include "ReShade.fxh"

// Function to calculate Luminance (Rec.709 coefficients)
float rgb_to_luma(float3 color)
{
    return dot(color, float3(0.2126, 0.7152, 0.0722));
}

// 8-verbundener Laplacian Kernel für RGB - ANGEPASSTE GEWICHTUNGEN
float3 laplacian_filter_rgb_8_connected(float2 texcoord, float2 pixel_size)
{
    float3 center	= tex2D(ReShade::BackBuffer, texcoord).rgb;
    float3 top   	= tex2D(ReShade::BackBuffer, texcoord + float2(0, -pixel_size.y)).rgb;
    float3 bottom	= tex2D(ReShade::BackBuffer, texcoord + float2(0, pixel_size.y)).rgb;
    float3 left  	= tex2D(ReShade::BackBuffer, texcoord + float2(-pixel_size.x, 0)).rgb;
    float3 right 	= tex2D(ReShade::BackBuffer, texcoord + float2(pixel_size.x, 0)).rgb;
    float3 top_left  = tex2D(ReShade::BackBuffer, texcoord + float2(-pixel_size.x, -pixel_size.y)).rgb;
    float3 top_right = tex2D(ReShade::BackBuffer, texcoord + float2(pixel_size.x, -pixel_size.y)).rgb;
    float3 bottom_left = tex2D(ReShade::BackBuffer, texcoord + float2(-pixel_size.x, pixel_size.y)).rgb;
    float3 bottom_right = tex2D(ReShade::BackBuffer, texcoord + float2(pixel_size.x, pixel_size.y)).rgb;

    return -0.25 * (left + right + top + bottom + top_left + top_right + bottom_left + bottom_right) + (2.0 * center); // 8-verbunden, gleichmäßige negative Gewichtung, Zentrum Gewicht erhöht
}

// 8-verbundener Laplacian Kernel für Luma - ANGEPASSTE GEWICHTUNGEN
float laplacian_filter_luma_8_connected(float2 texcoord, float2 pixel_size)
{
    float luma_center	= rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord).rgb);
    float luma_top   	= rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(0, -pixel_size.y)).rgb);
    float luma_bottom	= rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(0, pixel_size.y)).rgb);
    float luma_left  	= rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(-pixel_size.x, 0)).rgb);
    float luma_right 	= rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(pixel_size.x, 0)).rgb);
    float luma_top_left  = rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(-pixel_size.x, -pixel_size.y)).rgb);
    float luma_top_right = rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(pixel_size.x, -pixel_size.y)).rgb);
    float luma_bottom_left = rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(-pixel_size.x, pixel_size.y)).rgb);
    float luma_bottom_right = rgb_to_luma(tex2D(ReShade::BackBuffer, texcoord + float2(pixel_size.x, pixel_size.y)).rgb);

    return -0.25 * (luma_left + luma_right + luma_top + luma_bottom + luma_top_left + luma_top_right + luma_bottom_left + luma_bottom_right) + (2.0 * luma_center); // 8-verbunden, gleichmäßige negative Gewichtung, Zentrum Gewicht erhöht
}


float3 chaos_sharpen(float4 vpos : SV_Position, float2 texcoord : TEXCOORD) : SV_Target
{
    // 1. Original pixel
    float3 ori = tex2D(ReShade::BackBuffer, texcoord).rgb;
    float2 pixel_offset = BUFFER_PIXEL_SIZE * SHARPEN_RADIUS;

    // 2. Laplacian Filtering for RGB (8-connected)
    float3 laplacian_rgb = laplacian_filter_rgb_8_connected(texcoord, pixel_offset);

    // 3. Laplacian Filtering for Luma (8-connected)
    float luma_ori = rgb_to_luma(ori);
    float laplacian_luma_val = laplacian_filter_luma_8_connected(texcoord, pixel_offset);
    float3 laplacian_luma = float3(laplacian_luma_val, laplacian_luma_val, laplacian_luma_val);


    // 4. Apply Laplacian Sharpening
    float3 sharp_pre_clamp_rgb;
    float rgb_chaos_factor;

    if (LOG_SCALE_RGB) // Check the renamed variable
    {
        float log_base = 10.0;
        float min_chaos_val = 1.0;
        float max_chaos_val = 100.0;
        float remapped_chaos = min_chaos_val * pow(max_chaos_val / min_chaos_val, rgb_sharpening_strength / 10.0);
        rgb_chaos_factor = remapped_chaos;
        sharp_pre_clamp_rgb = ori + laplacian_rgb * rgb_chaos_factor; // Apply RGB Laplacian with factor
    }
    else
    {
        rgb_chaos_factor = rgb_sharpening_strength;
        sharp_pre_clamp_rgb = ori + laplacian_rgb * rgb_chaos_factor;
    }


    float3 luma_sharp_rgb = ori + laplacian_luma * luma_sharpening_strength;


    // 5. Combine RGB and Luma Laplacian Sharpening
    float3 sharp_pre_clamp_combined = sharp_pre_clamp_rgb + (luma_sharp_rgb - ori);


    // 6. Color Preservation Clamp
    float3 sharp = clamp(sharp_pre_clamp_combined, ori - COLOR_PRESERVATION, ori + COLOR_PRESERVATION);

    // 7. Limit Maximum Sharpening Strength
    sharp = lerp(ori, sharp, MAX_SHARPEN_STRENGTH);


    // 8. Debug View
    if (DEBUG_VIEW == 1) // Show Laplacian RGB Output
    {
        return laplacian_rgb * 0.5 + 0.5; // Normalize and center for viewing
    }
    else if (DEBUG_VIEW == 2) // Show Sharp (Pre-Clamp - Combined Laplacian)
    {
        return sharp_pre_clamp_combined;
    }
    else // Normal Output oder DEBUG_VIEW == 0
    {
        return sharp;
    }
}

technique RGB_Sharpening
{
    pass
    {
        VertexShader = PostProcessVS;
        PixelShader = chaos_sharpen;
    }
}
