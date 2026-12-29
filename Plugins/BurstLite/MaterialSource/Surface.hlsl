// Unlit art direction. All shell markings use rest-space positions, so the
// porcelain design stays on each shard. No texture or scene samples.
float3 N = normalize(NWorld+float3(.00001,0.,0.));
float3 V = normalize(EyeDir);
float3 light = normalize(float3(-.65,-.55,.65));
float3 H = normalize(light+V);
float gloss = saturate(dot(N,H));
float rim = 1.-abs(dot(N,V));
float sky = saturate(N.z*.5+.5);
float key = saturate(dot(N,light));
float3 diffuse = float3(.17,.23,.34)+sky*float3(.22,.22,.25)+key*float3(.76,.67,.46);
float3 sun = float3(1.28,1.04,.72)*pow(gloss,72.);
float3 R = reflect(-V,N);
float horizon = smoothstep(-.06,.025,R.z);
float window = smoothstep(.9,.952,dot(R,normalize(float3(-.32,.93,.24))));
float3 cool = float3(.34,.68,.9);
float3 gold = float3(.90,.48,.108);
if(Layer>.90) return Paint*2.7;
if(Layer>.68) return Paint*(.42+.68*key+1.14*rim)+sun*.55;
if(Layer>.47) return Paint*(1.04+.66*sky)+sun*1.7;
if(Layer>.33)
{
    float3 pane = lerp(float3(.022,.118,.19),float3(.24,.64,.78),horizon);
    float glint = pow(saturate(dot(R,normalize(float3(-.15,-.72,.65)))),18.);
    return pane*Paint+float3(.74,.92,1.)*(pow(rim,3.)*.98+glint*3.+window*1.35)+sun*2.;
}
if(Layer>.023 && Layer<.214) return float3(.92,.715,.49)*(.62+.44*sky)+sun*.08;
if(Layer>.11) return Paint*diffuse+sun*.18;
float z = saturate(LocalP.z/max(Height,1.));
float az = atan2(LocalP.y, LocalP.x+.00001);
float wave = .5+.5*cos(az*12.);
float arc = .5+.5*cos(az*12.+3.141593);
float3 ivory = float3(.86,.89,.81);
float3 blue = lerp(float3(.015,.032,.104),float3(.025,.206,.37),saturate(1.-abs(z-.42)*3.2));
float3 glaze = blue;
float scallop = abs(z-(.295+.041*wave));
float top = abs(z-(.56-.045*wave));
float petals = abs(z-(.41+.059*sin(az*12.)));
float feather = abs(frac(az*1.90986+.5)-.5);
float fan = abs(z-.41)/.14;
float featherEdge = .29*(1.-fan*fan);
float motif = 1.-smoothstep(.004,.014,feather-featherEdge);
float stem = 1.-smoothstep(.009,.025,feather);
glaze = lerp(glaze,lerp(float3(.08,.47,.55),ivory,saturate(fan*1.1)),motif);
glaze = lerp(glaze,blue,(.88*stem+.70*(1.-smoothstep(.001,.007,petals)))*motif);
glaze = lerp(glaze,ivory,1.-smoothstep(.004,.011,min(top,scallop)));
glaze = lerp(glaze,ivory,step(.677,z)*step(z,.902)+step(z,.145)*step(.082,z));
glaze = lerp(glaze,blue,step(.69,z)*step(z,.875)*smoothstep(.68,.71,.65+arc*.18-(z-.695)*.69));
float lines = min(min(abs(z-.064),abs(z-.16)),min(abs(z-.63),abs(z-.928)));
float goldBand = max(1.-smoothstep(.006,.009,lines),max(step(.966,z),step(z,.023)));
goldBand = max(goldBand,(1.-smoothstep(.003,.006,min(abs(z-.19),abs(z-.601)))));
goldBand = max(goldBand,(1.-smoothstep(.003,.007,abs(feather-featherEdge)))*step(fan,.98));
glaze = lerp(glaze,gold,goldBand);
float stripe = pow(saturate(1.-abs(R.y+.74)),32.)*saturate(N.z+.72);
float3 shine = sun*1.85+cool*(.21*window+.12*stripe+.19*pow(rim,3.));
return Paint*glaze*diffuse+shine+goldBand*gold*(.17+.57*pow(gloss,12.));
