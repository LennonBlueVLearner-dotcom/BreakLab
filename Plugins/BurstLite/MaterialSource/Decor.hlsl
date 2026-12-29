// A UV-driven pattern on the intact sample props makes transfer during motion easy to inspect.
float3 n=normalize(NWorld+float3(1e-5,0.,0.));
float3 v=normalize(EyeDir);
float rim=1.-saturate(abs(dot(n,v)));
float key=dot(n,normalize(float3(-.66,-.39,.64)));
float sheen=pow(saturate(dot(reflect(-v,n),normalize(float3(-.44,-.3,.85)))),18.);
float2 q=frac(UV);
float grain=.91+.08*sin(83.*q.y+4.*sin(7.*q.x+13.*q.y)+cos(q.x*14.));
float limit=min(min(q.x,1.-q.x),min(q.y,1.-q.y));
float edge=1.-smoothstep(.006,.017,limit);
float inlay=(1.-smoothstep(.002,.009,abs(limit-.047)))*.18;
float3 body=Paint*Base;
float3 tint=body*(.81+.33*key+.24*n.z)*grain;
return tint*(1.0-.32*edge)+body*inlay+(.028+.36*sheen+rim*rim*.18)*float3(.88,.96,1.);
