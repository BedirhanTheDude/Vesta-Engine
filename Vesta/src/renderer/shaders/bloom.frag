#version 430 core

// Single shader for both bright pixel extraction and both blur directions

in vec2 vTexCoord;

out vec4 FragColor;

layout (binding = 0) uniform sampler2D uSource;

uniform bool uExtract;
uniform bool uHorizontal;
uniform float uThreshold = 1.0;

const float weights[5] = float[](
	0.2270270270,
    0.1945945946,
    0.1216216216,
    0.0540540541,
    0.0162162162
);

vec3 extractBrightness(vec3 color) {
    float brightness = max(color.r, max(color.g, color.b));

    float contribution = max(brightness - uThreshold, 0.0) / max(brightness, 0.0001);

    return color * contribution;
}

vec3 gaussianBlur() {
    vec2 texelSize = 1.0 / vec2(textureSize(uSource, 0));

    vec2 direction = uHorizontal ? vec2(texelSize.x, 0.0) : vec2(0.0, texelSize.y);

    vec3 result = texture(uSource, vTexCoord).rgb * weights[0];

    for (int i = 1; i < 5; ++i) {
        vec2 offset = direction * float(i);

        result += texture(uSource, vTexCoord + offset).rgb * weights[i];

        result += texture(uSource, vTexCoord - offset).rgb * weights[i];
    }

    return result;
}

void main() {
    if (uExtract) {
        vec3 color = texture(uSource, vTexCoord).rgb;
        FragColor = vec4(extractBrightness(color), 1.0);
    }
    else {
        FragColor = vec4(gaussianBlur(), 1.0);
    }
}