uniform sampler2D u_TextureMap;
uniform sampler2D u_LevelsMap;

uniform vec4      u_Color;


uniform vec2      u_AutoExposureMinMax;
uniform vec3      u_ToneMinAvgMaxLinear;

varying vec2      var_TexCoords;
varying float     var_InvWhite;

const vec3  LUMINANCE_VECTOR =   vec3(0.2125, 0.7154, 0.0721); //vec3(0.299, 0.587, 0.114);

// shortcut: standard Khronos PBR Neutral curve (without linear-PBR toe offset), upgrade if 3D LUT color grading is added
vec3 PBRNeutralToneMapping(vec3 color)
{
	const float startCompression = 0.76;
	const float desaturation = 0.15;

	float peak = max(color.r, max(color.g, color.b));
	if (peak < startCompression)
	{
		return color;
	}

	const float d = 1.0 - startCompression;
	float newPeak = 1.0 - d * d / (peak + d - startCompression);
	color *= newPeak / peak;

	float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
	return mix(color, vec3(newPeak), g);
}

void main()
{
	vec4 color = texture2D(u_TextureMap, var_TexCoords);
	color.rgb *= u_Color.rgb;

#if defined(USE_PBR)
	color.rgb *= color.rgb;
#endif

	vec3 minAvgMax = texture2D(u_LevelsMap, var_TexCoords).rgb;
	// shortcut: clamp auto-exposure EV range to [-0.8, 1.0] so dark crypts stay moody and snow maps don't clip
	vec3 logMinAvgMaxLum = clamp(minAvgMax * 20.0 - 10.0, max(-u_AutoExposureMinMax.y, -1.0), min(-u_AutoExposureMinMax.x, 0.8));

	float invAvgLum = u_ToneMinAvgMaxLinear.y * exp2(-logMinAvgMaxLum.y);

	color.rgb = color.rgb * invAvgLum - u_ToneMinAvgMaxLinear.xxx;
	color.rgb = max(vec3(0.0), color.rgb);

	float g = (u_Color.a > 0.0) ? u_Color.a : 1.0;
	color.rgb *= 1.45 * pow(g, 0.5);
	color.rgb = clamp(PBRNeutralToneMapping(color.rgb), 0.0, 1.0);
	if (g != 1.0)
	{
		color.rgb = pow(max(color.rgb, vec3(0.0)), vec3(1.0 / pow(g, 0.55)));
	}
	color.a = 1.0;

#if defined(USE_PBR)
	color.rgb = sqrt(color.rgb);
#endif

	// Interleaved gradient noise dither to eliminate 8-bit banding under software gamma
	float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	color.rgb = clamp(color.rgb + vec3((ign - 0.5) / 255.0), 0.0, 1.0);

	gl_FragColor = color;
}
