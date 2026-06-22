uniform sampler2D tex;
uniform vec3 light_pos_v;

uniform vec3 Ia;
uniform vec3 Id;
uniform vec3 Is;
uniform vec3 ma;
uniform vec3 md;
uniform vec4 ms;
uniform float alpha;

varying vec3 Normal;
varying vec3 Position;
varying vec2 texCoord;

void main(void)
{
    vec3 ambient = Ia * ma;

    vec3 L = normalize(light_pos_v - Position);
    float diff = max(dot(Normal, L), 0.0);
    vec3 color_dif = Id * md * diff;

    vec3 V = normalize(-Position);
    vec3 R = reflect(-L, Normal);
    float spec = pow(max(dot(R, V), 0.0), ms.w);
    vec3 color_spec = Is * ms.xyz * spec;

    vec3 lighting = ambient + color_dif + color_spec;
    vec4 texColor = texture2D(tex, texCoord);
    gl_FragColor = vec4(lighting * texColor.rgb, alpha);
}