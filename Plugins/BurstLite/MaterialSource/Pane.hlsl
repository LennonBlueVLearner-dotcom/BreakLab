// UVs cover a single sheet. Analytic sky bounce avoids a scene-colour read.
float2 q = saturate(UV);
float2 edgeDist = min(q,1-q);
float f = min(edgeDist.x,edgeDist.y);
float e = 1.0 - smoothstep(.002,.014,f);
float x = q.x-.43*q.y+.22*ViewRay.y;
float bands = smoothstep(.16,.165,x)*(1-smoothstep(.279,.284,x))
            +.8*smoothstep(.303,.304,x)*(1-smoothstep(.323,.325,x))
            +.42*smoothstep(.682,.684,x)*(1-smoothstep(.798,.80,x));
float sheen = .5+.5*cos((x+.17)*6.283185);
float3 glass = lerp(float3(.034,.22,.32),float3(.22,.68,.77),q.y)
             + float3(.39,.58,.58)*(bands+.36*sheen)+e*float3(.74,1.25,1.48);
float cover = saturate(.28 + .12*sheen + .23*bands + .52*e);
