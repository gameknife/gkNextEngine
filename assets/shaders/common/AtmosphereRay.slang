#ifndef GK_ATMOSPHERE_RAY_SLANG
#define GK_ATMOSPHERE_RAY_SLANG

float3 ReconstructWorldPosition(
    UniformBufferObject camera, int2 pixel, uint2 size, float depth)
{
    const float2 ndc = ((float2(pixel) + 0.5f) / float2(size)) * 2.0f - 1.0f;
    const float4 viewPositionH = mul(camera.ProjectionInverse, float4(ndc, depth, 1.0f));
    const float safeW = abs(viewPositionH.w) > 1.0e-6f
        ? viewPositionH.w
        : (viewPositionH.w >= 0.0f ? 1.0e-6f : -1.0e-6f);
    const float3 viewPosition = viewPositionH.xyz / safeW;
    return mul(camera.ModelViewInverse, float4(viewPosition, 1.0f)).xyz;
}

float3 WorldRayDirection(UniformBufferObject camera, int2 pixel, uint2 size)
{
    const float2 ndc = ((float2(pixel) + 0.5f) / float2(size)) * 2.0f - 1.0f;
    const float4 viewTarget = mul(camera.ProjectionInverse, float4(ndc, 1.0f, 1.0f));
    // Transform a direction directly: subtracting two world positions at the near
    // plane loses precision and produces visible bands in the horizon fog.
    return normalize(mul(camera.ModelViewInverse, float4(normalize(viewTarget.xyz), 0.0f)).xyz);
}

float HeightFogTransmittance(
    FAtmosphereParams params, float3 cameraPosition, float3 direction, float distance, bool sky)
{
    const float startDistance = sky ? params.FogStartDistance : min(params.FogStartDistance, distance);
    const float activeDistance = distance - startDistance;
    if ((!sky && activeDistance <= 0.0f) || params.FogDensity <= 0.0f)
    {
        return 1.0f;
    }
    const float3 fogStartPosition = cameraPosition + direction * startDistance;
    const float startDensity =
        params.FogDensity * exp(clamp(
            -params.FogHeightFalloff * (fogStartPosition.y - params.FogBaseHeight), -80.0f, 80.0f));
    const float heightSlope = params.FogHeightFalloff * direction.y;
    float opticalDepth;
    if (sky)
    {
        // The same medium continues to infinity for a sky ray. Upward rays leave
        // the layer; horizontal/downward rays reach the configured opacity cap.
        opticalDepth = heightSlope > 0.0f ? startDensity / heightSlope : 80.0f;
    }
    else
    {
        const float exponent = heightSlope * activeDistance;
        const float integralFactor = abs(exponent) < 1.0e-4f
            ? 1.0f
            : (1.0f - exp(clamp(-exponent, -80.0f, 80.0f))) / exponent;
        opticalDepth = max(startDensity * activeDistance * integralFactor, 0.0f);
    }
    const float rawTransmittance = exp(-opticalDepth);
    return max(rawTransmittance, 1.0f - params.FogMaxOpacity);
}

float CloudHash(float3 cell)
{
    float3 p = frac(cell * 0.1031f);
    p += dot(p, p.yzx + 33.33f);
    return frac((p.x + p.y) * p.z);
}

float CloudNoise(float3 position)
{
    const float3 cell = floor(position);
    const float3 f = smoothstep(float3(0.0f), float3(1.0f), frac(position));
    const float base = lerp(
        lerp(CloudHash(cell), CloudHash(cell + float3(1, 0, 0)), f.x),
        lerp(CloudHash(cell + float3(0, 1, 0)), CloudHash(cell + float3(1, 1, 0)), f.x), f.y);
    const float top = lerp(
        lerp(CloudHash(cell + float3(0, 0, 1)), CloudHash(cell + float3(1, 0, 1)), f.x),
        lerp(CloudHash(cell + float3(0, 1, 1)), CloudHash(cell + float3(1, 1, 1)), f.x), f.y);
    return lerp(base, top, f.z);
}

float CloudExtinction(FLocalCloudLayer cloud, float3 localPosition)
{
    if (cloud.PlanetRadius > 0.0f)
    {
        const float radialDistance = length(localPosition);
        const float height = (radialDistance - cloud.PlanetRadius - cloud.BaseAltitude) / cloud.Thickness;
        if (height <= 0.0f || height >= 1.0f)
        {
            return 0.0f;
        }

        // Sample the same weather field through the vertical profile of the shell. Its
        // Cartesian coordinates on the sphere keep the weather continuous at poles and seams.
        const float3 up = localPosition / radialDistance;
        const float3 ground = up * cloud.PlanetRadius;
        const float3 weatherPosition = ground * float3(0.50f, 1.15f, 0.68f) * (cloud.NoiseScale * 0.18f) +
            cloud.NoiseOffset;
        const float weather = CloudNoise(weatherPosition) * 0.72f + CloudNoise(weatherPosition * 2.0f + 14.3f) * 0.28f;
        const float coverage = smoothstep(1.0f - cloud.Coverage - 0.20f, 1.0f - cloud.Coverage + 0.12f, weather);
        if (coverage <= 0.0f)
        {
            return 0.0f;
        }
        const float3 p = (ground + up * (height * cloud.Thickness * 1.7f)) * cloud.NoiseScale + cloud.NoiseOffset;
        const float billow = CloudNoise(p);
        const float erosion = CloudNoise(p * 2.8f + 6.1f);
        const float top = lerp(0.42f, 1.0f, coverage * 0.6f + billow * 0.4f);
        const float profile = smoothstep(0.0f, 0.20f, height) * (1.0f - smoothstep(top - 0.24f, top, height));
        const float body = coverage * profile * smoothstep(0.23f, 0.72f, billow);
        return cloud.Extinction * smoothstep(0.02f, 0.70f, body - (1.0f - erosion) * 0.18f);
    }

    const float radius = length(localPosition.xz);
    const float height = localPosition.y / cloud.HalfHeight;
    const float edge = max(cloud.EdgeWidth, 1.0f);
    if (radius >= cloud.OuterRadius || abs(height) >= 1.0f ||
        radius <= cloud.InnerRadius - edge * 0.5f)
    {
        return 0.0f;
    }

    const float outer = 1.0f - smoothstep(cloud.OuterRadius - edge, cloud.OuterRadius, radius);
    const float inner = smoothstep(cloud.InnerRadius - edge * 0.5f, cloud.InnerRadius + edge, radius);
    const float3 noisePosition = localPosition * cloud.NoiseScale + cloud.NoiseOffset;
    const float billow = CloudNoise(noisePosition);
    const float detail = CloudNoise(noisePosition * 3.6f + 4.2f);
    // Broad billows shift the top of the deck. Fine noise erodes the silhouette into wisps.
    const float profile = (1.0f - smoothstep(0.26f, 0.96f, abs(height - (billow - 0.48f) * 0.7f))) *
                          (1.0f - smoothstep(0.78f, 1.0f, abs(height)));
    const float body = profile * smoothstep(0.22f, 0.65f, billow);
    const float shape = smoothstep(0.0f, 0.74f, body - (1.0f - detail) * 0.40f);
    return cloud.Extinction * outer * inner * shape;
}

float2 CloudRayInterval(FLocalCloudLayer cloud, float3 cameraPosition, float3 direction,
                        float surfaceDistance)
{
    if (cloud.Extinction <= 0.0f)
    {
        return float2(surfaceDistance, 0.0f);
    }
    const float3 origin = cameraPosition - cloud.Center;
    if (cloud.PlanetRadius > 0.0f)
    {
        // Closest approach is stable even for the final, distant view of the planet.
        const float closestT = -dot(origin, direction);
        const float3 closest = origin + closestT * direction;
        const float impactSquared = dot(closest, closest);
        const float innerRadius = cloud.PlanetRadius + cloud.BaseAltitude;
        const float outerRadius = innerRadius + cloud.Thickness;
        const float outerDiscriminant = outerRadius * outerRadius - impactSquared;
        if (outerDiscriminant <= 0.0f)
        {
            return float2(surfaceDistance, 0.0f);
        }
        const float outer = sqrt(outerDiscriminant);
        float2 interval = float2(max(0.0f, closestT - outer), min(surfaceDistance, closestT + outer));
        const float innerDiscriminant = innerRadius * innerRadius - impactSquared;
        if (innerDiscriminant > 0.0f)
        {
            const float inner = sqrt(innerDiscriminant);
            const float nearInner = closestT - inner;
            if (nearInner >= 0.0f && impactSquared < cloud.PlanetRadius * cloud.PlanetRadius)
            {
                interval.y = min(interval.y, nearInner);
            }
            else if (nearInner < 0.0f)
            {
                interval.x = max(interval.x, closestT + inner);
            }
        }
        return interval;
    }
    float2 interval = float2(0.0f, surfaceDistance);
    if (abs(direction.y) > 1.0e-6f)
    {
        const float y0 = (-cloud.HalfHeight - origin.y) / direction.y;
        const float y1 = ( cloud.HalfHeight - origin.y) / direction.y;
        interval = float2(max(interval.x, min(y0, y1)), min(interval.y, max(y0, y1)));
    }
    else if (abs(origin.y) >= cloud.HalfHeight)
    {
        return float2(surfaceDistance, 0.0f);
    }

    // The cylindrical bound avoids spending samples on the empty corners of the cloud deck.
    const float a = dot(direction.xz, direction.xz);
    const float c = dot(origin.xz, origin.xz) - cloud.OuterRadius * cloud.OuterRadius;
    if (a > 1.0e-8f)
    {
        const float b = dot(origin.xz, direction.xz);
        const float discriminant = b * b - a * c;
        if (discriminant <= 0.0f)
        {
            return float2(surfaceDistance, 0.0f);
        }
        const float root = sqrt(discriminant);
        interval = float2(max(interval.x, (-b - root) / a), min(interval.y, (-b + root) / a));
    }
    else if (c >= 0.0f)
    {
        return float2(surfaceDistance, 0.0f);
    }
    return interval;
}

#endif
