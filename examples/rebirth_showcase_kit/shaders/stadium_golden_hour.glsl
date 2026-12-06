#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform float u_time_sec;
uniform vec2 u_ball_uv;
uniform vec2 u_camera_shake;
uniform float u_boss_intensity;
uniform float u_bloom_boost;
uniform float u_vignette_strength;
uniform float u_grade_warmth;

void main() {
    vec2 uv = clamp(vTexCoord + u_camera_shake * 0.0012, 0.0, 1.0);
    vec4 center = texture(uTexture, uv);

    // Warm golden-hour dusk sunlight wash from top stadium rim + soft atmospheric flare.
    float horizonFactor = smoothstep(1.0, 0.12, uv.y);
    float warmth = clamp(u_grade_warmth, -1.0, 1.0);
    vec3 warmDusk = mix(vec3(0.98, 0.94, 0.90), vec3(1.10, 0.96, 0.76), horizonFactor * 0.55)
                  + vec3(0.14, 0.03, -0.14) * warmth;

    float bossNorm = clamp(u_boss_intensity, 0.0, 1.0);
    float bloomGain = 1.0 + clamp(u_bloom_boost, 0.0, 2.0) * 0.65;
    float ballDist = length(uv - u_ball_uv);
    float shimmer = 0.88 + 0.12 * sin(u_time_sec * 5.0 + uv.x * 4.0);
    float rimFlare = smoothstep(0.30, 0.02, ballDist) * (0.25 + 0.75 * bossNorm) * shimmer;
    vec3 goldRim = vec3(1.0, 0.82, 0.42) * rimFlare * 0.34 * bloomGain;

    // Gentle stadium horizon flare across upper floodlight band.
    float topBand = smoothstep(0.55, 0.96, uv.y) * 0.14 * (0.5 + 0.5 * bossNorm) * bloomGain;
    vec3 sunFlare = vec3(1.0, 0.76, 0.38) * topBand;

    vec2 dv = uv - vec2(0.5);
    float vigBoost = clamp(u_vignette_strength, 0.0, 1.0);
    float vignette = clamp(1.0 - (0.28 + 0.65 * vigBoost) * dot(dv, dv), max(0.25, 0.74 - 0.49 * vigBoost), 1.0);

    vec3 graded = (center.rgb * warmDusk + goldRim + sunFlare) * vignette;
    FragColor = vec4(clamp(graded, 0.0, 1.0), center.a);
}
