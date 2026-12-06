#version 330 core
in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTexture;

void main() {
    vec4 center = texture(uTexture, vTexCoord);
    vec2 stepUv = vec2(1.0 / 256.0, 1.0 / 240.0);

    vec3 glow =
        texture(uTexture, clamp(vTexCoord + vec2( stepUv.x, 0.0), 0.0, 1.0)).rgb +
        texture(uTexture, clamp(vTexCoord + vec2(-stepUv.x, 0.0), 0.0, 1.0)).rgb +
        texture(uTexture, clamp(vTexCoord + vec2(0.0,  stepUv.y), 0.0, 1.0)).rgb +
        texture(uTexture, clamp(vTexCoord + vec2(0.0, -stepUv.y), 0.0, 1.0)).rgb;
    glow *= 0.25;

    float bright = max(max(glow.r, glow.g), glow.b);
    float halo = smoothstep(0.58, 1.0, bright) * 0.24;

    vec2 dv = vTexCoord - vec2(0.5);
    float vignette = clamp(1.0 - 0.32 * dot(dv, dv), 0.72, 1.0);
    float scanline = 1.0 - 0.06 * step(0.5, fract(vTexCoord.y * 240.0));

    vec3 coolNight = center.rgb * vec3(0.95, 0.99, 1.06) + glow * halo;
    coolNight *= vignette * scanline;
    FragColor = vec4(clamp(coolNight, 0.0, 1.0), center.a);
}
