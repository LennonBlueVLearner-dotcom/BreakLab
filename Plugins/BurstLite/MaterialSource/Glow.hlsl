float q = saturate((Age-T1.y)/max(T3.y,.005));
float k = (1.-q)*(1.-q);
return Paint*Intensity*(k*7.5);
