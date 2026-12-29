// One double-sided translucent skin per wedge, plus the actual cut wall.
// Local offsets produce glints with no texture, reflection probe or scene read.
float3 n = normalize(NWorld+float3(1e-5,0.,0.));
float3 v = normalize(EyeDir);
float3 r = reflect(-v,n);
float grazing = 1.-abs(dot(n,v));
float horizon = smoothstep(-.19,.11,r.z+.018*Pz);
float facet = saturate(.46+Pz*.021-Relative.y*.015);
float diagonal = Relative.y*.037-.032*Pz+r.y*1.31+r.x*.54;
float streak = 1.-smoothstep(.035,.082,abs(diagonal-.06));
streak += .26*(1.-smoothstep(.11,.32,abs(diagonal+.35)));
float spec = pow(saturate(dot(r,normalize(float3(-.28,-.56,.78)))),26.);
float edge = step(.48,Layer);
float3 base = lerp(float3(.012,.17,.29),float3(.34,.77,1.06),horizon);
float3 ice = base*(Paint*1.1)*(.66+.48*facet)+float3(.76,.93,1.)*(.8*streak+2.2*spec+1.52*grazing*grazing);
float3 cut = Paint*(1.33+.38*facet+.52*spec+.31*grazing);
float3 crystal = lerp(ice,cut,edge)*(Layer>.90?2.6:1.);
float coverage = lerp(saturate(.31+Paint.r*.21+.33*grazing+.25*streak+.6*spec),.95,edge);
