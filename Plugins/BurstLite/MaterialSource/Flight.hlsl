// Distances are cm, gravity 980 cm/s^2. P and V are in world axes.
// Ground height uses a basis vector instead of large absolute world positions.
float3 P = float3(T0,T1.x);
float3 vel = float3(T2,T3.x);
float3 axis = normalize(float3(vel.y+71.,-vel.x+107.,vel.z*.31+36.) + float3(5.1,-3.7,2.)*T3.y);
float t = max(0.,Age-T1.y);
float sa, ca;
sincos(T3.y*min(t,.82),sa,ca);
float3 turn = P*ca+cross(axis,P)*sa+axis*dot(axis,P)*(1.-ca);
float h = max(0.,dot(UpBasis,LocalP) + Depth - P.z);
float hitSpeed = sqrt(vel.z*vel.z+1960.*h);
float first = max(0.,(vel.z+hitSpeed)/980.);
float rebound = hitSpeed*.255;
float interval = rebound*(2./980.);
float a = min(first,t);
float b = clamp(t-first,0.,interval);
float c = clamp(t-first-interval,0.,interval*.25);
float z = h+a*(vel.z-490.*a)+b*(rebound-490.*b)+c*(.25*rebound-490.*c);
float advance = a/(1.+.58*a)+b*.26+c*.09;
float3 travel = float3(vel.xy*advance,z-h);
float rest = smoothstep(first,first+.17,t);
turn.z *= 1.-.86*rest;
float fade = 1.-smoothstep(Life*.69+frac(abs(T3.y)*1.813)*Life*.16,Life,Age);
float3 piece = travel+turn*fade;
// Prevent the lower edge of a spinning plate going through the catch plane.
piece.z = max(piece.z,-h + min(.45,h)*rest*fade);
return piece-P;
