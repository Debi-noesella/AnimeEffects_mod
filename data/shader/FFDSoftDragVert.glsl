#version 330

in vec3 inPosition;
in vec3 inWorldPosition;
in vec3 inXArrow;
in vec3 inYArrow;
in float inHullWeight;

out vec3 outPosition;

uniform vec2 uFocusPosition;
uniform vec2 uBrushVel;
uniform float uBrushRadius;
uniform int uHardness;
uniform float uDividable;
uniform bool uUseHullWeight;

void main(void)
{
    float distanceToFocus = length(inWorldPosition.xy - uFocusPosition);
    float distanceRate = min(distanceToFocus / uBrushRadius, 1.0);
    float exponent = 2.0 + 2.0 * float(uHardness);
    float influence = 1.0 - pow(distanceRate, exponent);
    if (uUseHullWeight) {
        influence = inHullWeight;
    }

    float lenX = max(length(inXArrow.xy), uDividable);
    float lenY = max(length(inYArrow.xy), uDividable);
    vec2 localVelocity = vec2(
        dot(uBrushVel, inXArrow.xy) / (lenX * lenX),
        dot(uBrushVel, inYArrow.xy) / (lenY * lenY)
    );

    outPosition = inPosition + vec3(localVelocity * influence, 0.0);
}
