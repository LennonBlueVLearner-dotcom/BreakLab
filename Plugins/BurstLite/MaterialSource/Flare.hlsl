float t = max(0.,Age-T1.y);
float q = saturate(t/max(T3.y,.005));
float3 travel = float3(T2,T3.x) * (t/(1.+3.2*t));
float grow = (t>0. && q<1.) ? lerp(.36,1.3,sqrt(q)) : 0.;
return float3(T0,T1.x)*(grow-1.)+travel;
