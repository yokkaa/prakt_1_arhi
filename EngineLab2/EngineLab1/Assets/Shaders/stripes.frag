#version 330
in vec2 fragTexCoord;
out vec4 finalColor;
uniform sampler2D texture0;
uniform vec4 baseColor;
uniform float frequency;
uniform vec3 accent;
void main() {
    float stripe=step(0.5,fract(fragTexCoord.x*frequency));
    finalColor=texture(texture0,fragTexCoord)*baseColor*vec4(mix(accent,vec3(1.0),stripe),1.0);
}
