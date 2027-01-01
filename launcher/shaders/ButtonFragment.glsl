#version 330 core

in vec2 texCoords;
out vec4 FragColor;

uniform vec4 colour;
uniform vec2 buttonSize;
uniform bool focused;

void main() {
    const float radius = 12.0;
    vec2 p = (texCoords - vec2(0.5)) * buttonSize;
    vec2 q = abs(p) - buttonSize * 0.5 + vec2(radius);
    float distance = length(max(q, vec2(0.0))) + min(max(q.x, q.y), 0.0) - radius;
    float aa = max(fwidth(distance), 0.75);

    float edge = 1.0 - smoothstep(-aa * 0.5, aa * 0.5, distance);
    float borderWidth = focused ? 3.0 : 1.5;
    float border = smoothstep(-borderWidth - aa * 0.5,
                              -borderWidth + aa * 0.5, distance);

    vec3 fill = clamp(colour.rgb, 0.0, 1.0) * mix(0.93, 1.05, texCoords.y);
    vec3 borderColour = focused ? vec3(0.38, 0.91, 0.94) :
                                 vec3(0.32, 0.40, 0.48);

    FragColor = vec4(mix(fill, borderColour, border), edge);
}
