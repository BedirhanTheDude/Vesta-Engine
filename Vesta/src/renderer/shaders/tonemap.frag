#version 430 core

const int TONEMAP_REINHARD = 0;
const int TONEMAP_ACES = 1;

in vec2 vTexCoord;

out vec4 FragColor;

layout (binding = 0) uniform sampler2D uHDRBuffer;
layout (binding = 1) uniform sampler2D uBloomBuffer;

uniform float uBloomStrength;
uniform float uExposureEV;
uniform int uToneMapOperator = 1;

vec3 reinhard(vec3 color) {
	return color / (color + vec3(1.0));
}

vec3 acesFilm(vec3 color) {
	const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;

    return clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
}


vec3 linearToSRGB(vec3 color) {
    vec3 lower = color * 12.92;
    vec3 upper = 1.055 * pow(color, vec3(1.0 / 2.4)) - 0.055;

    return mix(upper, lower, lessThanEqual(color, vec3(0.0031308)));
}

float interleavedGradientNoise(vec2 position) {
    return fract(52.9829189 * fract(dot(position, vec2(0.06711056, 0.00583715))));
}

void main() {

    vec3 color = texture(uHDRBuffer, vTexCoord).rgb;
    vec3 bloom = texture(uBloomBuffer, vTexCoord).rgb;

    color += bloom * uBloomStrength;

    // Exposure
    color *= exp2(uExposureEV);
    color = max(color, vec3(0.0));

    // Tone mapping
    switch (uToneMapOperator) {
        case TONEMAP_REINHARD:
            color = reinhard(color);
            break;

        case TONEMAP_ACES:
            color = acesFilm(color);
            break;

        default:
            color = clamp(color, 0.0, 1.0);
            break;
    }

    color = linearToSRGB(color);

    // Dithering
    float noise = interleavedGradientNoise(gl_FragCoord.xy);
    color += (noise - 0.5) / 255.0;

    FragColor = vec4(color, 1.0);
}