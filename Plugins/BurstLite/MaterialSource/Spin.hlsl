// The spin axis is constant over the entire shard, including its bevel.
float3 vel = float3(T2,T3.x);
float3 axis = normalize(float3(vel.y+71.,-vel.x+107.,vel.z*.31+36.) + float3(5.1,-3.7,2.)*T3.y);
float t = max(0.,Age-T1.y);
float sa, ca;
sincos(T3.y*min(t,.82),sa,ca);
float3 turnN = Initial*ca+cross(axis,Initial)*sa+axis*dot(axis,Initial)*(1.-ca);
