uniform sampler2D u_TextureMap;
uniform sampler2D u_LevelsMap;

uniform vec4      u_Color;


uniform vec2      u_AutoExposureMinMax;
uniform vec3      u_ToneMinAvgMaxLinear;

varying vec2      var_TexCoords;
varying float     var_InvWhite;

const vec3  LUMINANCE_VECTOR =   vec3(0.2125, 0.7154, 0.0721); //vec3(0.299, 0.587, 0.114);

// shortcut: ACES fitted filmic curve (Narkowicz 2015), upgrade to full AgX LUT if 3D LUT pass is added
vec3 FilmicACES(vec3 x)
{
	const float a = 2.51;
	const float b = 0.03;
	const float c = 2.43;
	const float d = 0.59;
	const float e = 0.14;
	return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main()
{
	vec4 color = texture2D(u_TextureMap, var_TexCoords) * u_Color;

#if defined(USE_PBR)
	color.rgb *= color.rgb;
#endif

	vec3 minAvgMax = texture2D(u_LevelsMap, var_TexCoords).rgb;
	// shortcut: clamp auto-exposure EV range to [-1.5, 2.0] so dark crypts stay moody and snow maps don't clip
	vec3 logMinAvgMaxLum = clamp(minAvgMax * 20.0 - 10.0, max(-u_AutoExposureMinMax.y, -2.0), min(-u_AutoExposureMinMax.x, 1.5));

	float invAvgLum = u_ToneMinAvgMaxLinear.y * exp2(-logMinAvgMaxLum.y);

	color.rgb = color.rgb * invAvgLum - u_ToneMinAvgMaxLinear.xxx;
	color.rgb = max(vec3(0.0), color.rgb);

	color.rgb *= 1.45;
	color.rgb = clamp(color.rgb / (vec3(1.0) + max(color.rgb - vec3(0.75), vec3(0.0)) * 0.45), 0.0, 1.0);

#if defined(USE_PBR)
	color.rgb = sqrt(color.rgb);
#endif

	// Interleaved gradient noise dither to eliminate 8-bit banding under software gamma
	float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	color.rgb = clamp(color.rgb + vec3((ign - 0.5) / 255.0), 0.0, 1.0);

	gl_FragColor = color;
}
