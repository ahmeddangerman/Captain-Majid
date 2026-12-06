#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform float u_time_sec;
uniform vec2 u_ball_uv;
uniform vec2 u_camera_shake;
uniform float u_boss_intensity;

void main() {
    vec2 uv = clamp(vTexCoord + u_camera_shake * 0.0015, 0.0, 1.0);
    vec4 center = texture(uTexture, uv);
    vec2 stepUv = vec2(1.0 / 256.0, 1.0 / 240.0);

    vec3 glow =
        texture(uTexture, clamp(uv + vec2( stepUv.x, 0.0), 0.0, 1.0)).rgb +
        texture(uTexture, clamp(uv + vec2(-stepUv.x, 0.0), 0.0, 1.0)).rgb +
        texture(uTexture, clamp(uv + vec2(0.0,  stepUv.y), 0.0, 1.0)).rgb +
        texture(uTexture, clamp(uv + vec2(0.0, -stepUv.y), 0.0, 1.0)).rgb;
    glow *= 0.25;

    float bright = max(max(glow.r, glow.g), glow.b);
    float bossNorm = clamp(u_boss_intensity, 0.0, 1.0);
    float halo = smoothstep(0.58, 1.0, bright) * (0.24 + 0.16 * bossNorm);

    float ballDist = length(uv - u_ball_uv);
    float pulse = 0.85 + 0.15 * sin(u_time_sec * 6.0);
    float rim = smoothstep(0.22, 0.04, ballDist) * bossNorm * pulse;
    vec3 rimTint = vec3(0.45, 0.78, 1.0) * rim * 0.36;

    vec2 dv = uv - vec2(0.5);
    float vignette = clamp(1.0 - 0.32 * dot(dv, dv), 0.72, 1.0);
    float scanline = 1.0 - 0.06 * step(0.5, fract(uv.y * 240.0));

    vec3 coolNight = center.rgb * vec3(0.95, 0.99, 1.06) + glow * halo + rimTint;
    coolNight *= vignette * scanline;
    FragColor = vec4(clamp(coolNight, 0.0, 1.0), center.a);
}
