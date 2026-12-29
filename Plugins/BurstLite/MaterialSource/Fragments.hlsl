// Unlit shading for vertex-colored exteriors, newly exposed cut faces and splinters.
// No texture lookups or per-shard material instances.
float3 n = normalize(NWorld+float3(1e-5,0.,0.));
float3 v = normalize(EyeDir);
float3 light = normalize(float3(-.61,-.38,.69));
float3 reflected = reflect(-v,n);
float rim = pow(saturate(1.-abs(dot(n,v))),3.);
float key = saturate(dot(n,light)*.5+.5);
float sheen = pow(saturate(dot(reflected,light)),19.);
float mark = frac(dot(Relative,float2(.31,.71))+DepthCoord*.17);
float inner = smoothstep(.46,.52,Layer);
float sparks = step(.74,Layer);
float value = .53+.8*key+.20*saturate(n.z);
float3 lit = Paint*value + (0.02+.16*rim+.23*sheen)*float3(.71,.86,1.);
float3 broken = Paint*(.56+.63*key+.135*mark)+rim*.14;
float3 color = lerp(lit,broken,inner);
return lerp(color,Paint*(1.6+step(.92,Layer)*2.8),sparks);
