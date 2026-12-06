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
    vec2 uv = clamp(vTexCoord + u_camera_shake * 0.0010, 0.0, 1.0);
    vec4 base = texture(uTexture, uv);

    // Subtle crisp CRT scanlines & warm phosphor edge vignette.
    float scanline = 1.0 - 0.10 * step(0.5, fract(uv.y * 240.0));
    vec2 dv = uv - vec2(0.5);
    float vigBoost = clamp(u_vignette_strength, 0.0, 1.0);
    float vignette = clamp(1.0 - (0.42 + 0.65 * vigBoost) * dot(dv, dv), max(0.25, 0.65 - 0.40 * vigBoost), 1.0);

    float bossNorm = clamp(u_boss_intensity, 0.0, 1.0);
    float ballDist = length(uv - u_ball_uv);
    float pulse = 0.85 + 0.15 * sin(u_time_sec * 8.0);
    float aura = smoothstep(0.26, 0.02, ballDist) * bossNorm * pulse;
    float warmth = clamp(u_grade_warmth, -1.0, 1.0);
    vec3 warmTint = mix(vec3(1.02, 0.99, 0.94), vec3(1.12, 0.96, 0.72), aura * 0.5)
                  + vec3(0.14, 0.03, -0.14) * warmth;
    float luma = dot(base.rgb, vec3(0.2126, 0.7152, 0.0722));
    vec3 bloomLift = base.rgb * smoothstep(0.45, 1.0, luma) * (0.28 * clamp(u_bloom_boost, 0.0, 2.0));

    vec3 graded = (base.rgb * warmTint + bloomLift + vec3(0.32, 0.24, 0.08) * aura * 0.35) * scanline * vignette;
    FragColor = vec4(clamp(graded, 0.0, 1.0), base.a);
}
