uniform sampler2D u_ScreenDepthMap;

uniform vec4   u_ViewInfo; // zfar / znear, zfar, 1/width, 1/height

varying vec2   var_ScreenTex;

float getLinearDepthUnits(const float rawZ, const float zFarDivZNear, const float zFar)
{
	return zFar / mix(zFarDivZNear, 1.0, rawZ);
}

vec3 getViewPos(const vec2 tex, const float zFarDivZNear, const float zFar, out float outRawZ)
{
	outRawZ = texture2D(u_ScreenDepthMap, tex).r;
	float z = getLinearDepthUnits(outRawZ, zFarDivZNear, zFar);
	// shortcut: fixed tanHalfFov=0.85, upgrade to uniform if extreme FOVs need exact aspect
	vec2 ndc = tex * 2.0 - 1.0;
	return vec3(ndc.x * 0.85 * 1.333 * z, ndc.y * 0.85 * z, -z);
}

vec3 getEdgeWeightedNormal(const vec2 tex, const vec3 p, const float zFarDivZNear, const float zFar, const vec2 px)
{
	float rL, rR, rT, rB;
	vec3 pL = getViewPos(tex - vec2(px.x, 0.0), zFarDivZNear, zFar, rL);
	vec3 pR = getViewPos(tex + vec2(px.x, 0.0), zFarDivZNear, zFar, rR);
	vec3 pT = getViewPos(tex + vec2(0.0, px.y), zFarDivZNear, zFar, rT);
	vec3 pB = getViewPos(tex - vec2(0.0, px.y), zFarDivZNear, zFar, rB);

	vec3 dL = p - pL;
	vec3 dR = pR - p;
	vec3 dT = pT - p;
	vec3 dB = p - pB;

	float wL = 1.0 / (0.001 + dL.z * dL.z);
	float wR = 1.0 / (0.001 + dR.z * dR.z);
	float wT = 1.0 / (0.001 + dT.z * dT.z);
	float wB = 1.0 / (0.001 + dB.z * dB.z);

	vec3 n = vec3(0.0);
	n += normalize(cross(dB, dL)) * (wB * wL);
	n += normalize(cross(dL, dT)) * (wL * wT);
	n += normalize(cross(dT, dR)) * (wT * wR);
	n += normalize(cross(dR, dB)) * (wR * wB);
	return normalize(n);
}

float integrateArc(const float h1, const float h2, const float n)
{
	float cosN = cos(n);
	float sinN = sin(n);
	float a1 = -cos(2.0 * h1 - n) + cosN + 2.0 * h1 * sinN;
	float a2 = -cos(2.0 * h2 - n) + cosN + 2.0 * h2 * sinN;
	return 0.25 * (a1 + a2);
}

void main()
{
	float rawZ;
	float zFarDivZNear = u_ViewInfo.x;
	float zFar = u_ViewInfo.y;
	vec2 px = u_ViewInfo.zw;

	vec3 p = getViewPos(var_ScreenTex, zFarDivZNear, zFar, rawZ);
	// shortcut: rawZ < 0.305 viewmodel cutoff, upgrade if depthhack range changes
	if (rawZ < 0.305 || -p.z < 24.0 || -p.z > 1500.0)
	{
		gl_FragColor = vec4(1.0);
		return;
	}

	vec3 n = getEdgeWeightedNormal(var_ScreenTex, p, zFarDivZNear, zFar, px);
	vec3 viewDir = normalize(-p);
	vec3 pPull = p * 0.996;

	float ign = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
	float baseAngle = ign * 3.14159265;
	float radiusWorld = 24.0;
	float radiusUV = clamp((radiusWorld / -p.z) * 0.5, 0.004, 0.045);

	float ao = 0.0;
	// shortcut: 2 slices x 4 steps (16 taps), upgrade to 3x4 if GPU budget allows
	for (int s = 0; s < 2; s++)
	{
		float angle = baseAngle + float(s) * 1.5707963;
		vec2 dir = vec2(cos(angle), sin(angle));

		vec3 sliceDir = vec3(dir, 0.0);
		vec3 orthoDir = sliceDir - dot(sliceDir, viewDir) * viewDir;
		vec3 axis = normalize(cross(sliceDir, viewDir));
		vec3 projN = n - axis * dot(n, axis);
		float projNLen = length(projN);
		float cosN = clamp(dot(projN / max(projNLen, 1e-5), viewDir), -1.0, 1.0);
		float nAngle = sign(dot(orthoDir, projN)) * acos(cosN);

		float h1 = -1.0;
		float h2 = -1.0;

		for (int stepIdx = 1; stepIdx <= 4; stepIdx++)
		{
			float t = (float(stepIdx) + ign * 0.5) / 4.5;
			vec2 off = dir * (t * radiusUV);

			float r1, r2;
			vec3 s1 = getViewPos(var_ScreenTex + off, zFarDivZNear, zFar, r1);
			if (r1 >= 0.305)
			{
				vec3 d1 = s1 - pPull;
				float d1LenSq = dot(d1, d1);
				float atten1 = 1.0 / (1.0 + d1LenSq * 0.004);
				float c1 = dot(d1, viewDir) * inversesqrt(max(d1LenSq, 1e-5));
				h1 = max(h1, mix(-1.0, c1, atten1));
			}

			vec3 s2 = getViewPos(var_ScreenTex - off, zFarDivZNear, zFar, r2);
			if (r2 >= 0.305)
			{
				vec3 d2 = s2 - pPull;
				float d2LenSq = dot(d2, d2);
				float atten2 = 1.0 / (1.0 + d2LenSq * 0.004);
				float c2 = dot(d2, viewDir) * inversesqrt(max(d2LenSq, 1e-5));
				h2 = max(h2, mix(-1.0, c2, atten2));
			}
		}

		float a1 = nAngle + max(-acos(clamp(h1, -1.0, 1.0)) - nAngle, -1.5707963);
		float a2 = nAngle + min(acos(clamp(h2, -1.0, 1.0)) - nAngle, 1.5707963);
		ao += projNLen * integrateArc(a1, a2, nAngle);
	}

	ao = clamp(ao * 0.5, 0.0, 1.0);
	ao = mix(1.0, ao, 0.65);
	float distFade = clamp((-p.z - 500.0) / 1000.0, 0.0, 1.0);
	ao = mix(ao, 1.0, distFade);

	gl_FragColor = vec4(vec3(ao), 1.0);
}
