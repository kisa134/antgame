# v15.8: /Game/Mess/M_FleshState (an overlay on any body: wet, burnt, frozen, boiled, bloody) and /Game/Mess/M_Wound (a decal with relief: a bite, a cut, a trickle).
# Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<path>/make_flesh_materials.py" -unattended -nosplash -AllowCommandletRendering
import unreal
MEL, EAL, AT = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.AssetToolsHelpers.get_asset_tools()
MP = unreal.MaterialProperty
NOISE = """
struct N { float h(float2 p){ p=frac(p*float2(123.34,456.21)); p+=dot(p,p+45.32); return frac(p.x*p.y); }
 float v(float2 p){ float2 i=floor(p),f=frac(p); f=f*f*(3-2*f); return lerp(lerp(h(i),h(i+float2(1,0)),f.x),lerp(h(i+float2(0,1)),h(i+1),f.x),f.y); }
 float f(float2 p){ return v(p)*.5+v(p*2.03+7)*.27+v(p*4.1+3)*.15+v(p*8.3+11)*.08; } } n;
"""

def fresh(name):
    p = "/Game/Mess/" + name
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    return AT.create_asset(name, "/Game/Mess", unreal.Material, unreal.MaterialFactoryNew())

def scalar(m, name, val, y):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -900, y)
    e.set_editor_property("parameter_name", name); e.set_editor_property("default_value", val)
    return e

def custom(m, code, ins, y, out=unreal.CustomMaterialOutputType.CMOT_FLOAT4):
    c = MEL.create_material_expression(m, unreal.MaterialExpressionCustom, -500, y)
    c.set_editor_property("code", NOISE + code); c.set_editor_property("output_type", out)
    L = []
    for k in ins:
        i = unreal.CustomInput(); i.set_editor_property("input_name", k); L.append(i)
    c.set_editor_property("inputs", L)
    for k, e in ins.items(): MEL.connect_material_expressions(e, "", c, k)
    return c

def chan(m, src, r, g, b, a, y):
    k = MEL.create_material_expression(m, unreal.MaterialExpressionComponentMask, -200, y)
    for n, v in zip("rgba", (r, g, b, a)): k.set_editor_property(n, v)
    MEL.connect_material_expressions(src, "", k, ""); return k

def done(m, name):
    MEL.recompile_material(m); EAL.save_loaded_asset(m); unreal.log("ANTFLESH made " + name)

# ---------------------------------------------------------------- the overlay
m = fresh("M_FleshState")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
m.set_editor_property("used_with_skeletal_mesh", True)
uv = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, -200)
P = {k: scalar(m, k, 0.0, i * 90) for i, k in enumerate(["Wet", "Char", "Frost", "Cook", "Blood"])}
ins = dict(UV=uv, **P)
BODY = """
float a=n.f(UV*9), b=n.f(UV*31+5);
float3 col=float3(.02,.02,.02); float op=0, ro=.5; float em=0;
{ float k=saturate(Cook)*(.55+.25*a); col=lerp(col,lerp(float3(.62,.40,.34),float3(.72,.58,.50),b),step(.001,k)); op=k; ro=.45; }
{ float k=smoothstep(.62-Blood*.75,.72-Blood*.75,a)*step(.01,Blood); col=lerp(col,float3(.17,.004,.004),k); op=lerp(op,.9,k); ro=lerp(ro,.12,k); }
{ float k=saturate(Wet); float bead=smoothstep(.60,.66,b)*k; col=lerp(col,col*.4,k*.6); op=max(op,k*(.20+.25*bead)); ro=lerp(ro,.04+.05*b,k); }
{ float t=Char*1.35, k=smoothstep(a-.12,a+.10,t)*step(.01,Char), e=(smoothstep(a-.12,a-.02,t)-smoothstep(a-.02,a+.08,t))*step(.02,Char);
  float3 c=lerp(float3(.20,.07,.025),float3(.010,.008,.007),smoothstep(a,a+.3,t)); c=lerp(c,float3(.16,.012,.006),smoothstep(.66,.72,b)*.55);
  col=lerp(col,c,k); op=lerp(op,.97,k); ro=lerp(ro,.85,k); em=e*.35; }
{ float cr=pow(saturate(1-abs(n.f(UV*22+3)-.5)*9),2); float k=smoothstep(.95-Frost*.75,1.25-Frost*.75,a*.55+b*.65)*step(.01,Frost); float o=saturate(Frost*.30+k*.42+cr*Frost*.35); col=lerp(col,lerp(float3(.42,.62,.82),float3(.88,.95,1),saturate(k*.7+cr)),saturate(Frost*1.5)); op=max(op*(1-Frost*.5),o); ro=lerp(ro,lerp(.12,.6,k),saturate(Frost*1.5)); em*=1-saturate(Frost*2); }
"""
c1 = custom(m, BODY + "return float4(col,saturate(op));", ins, 0)
c2 = custom(m, BODY + "return float4(float3(1.0,.22,.03)*em*6,ro);", ins, 400)
MEL.connect_material_property(chan(m, c1, True, True, True, False, 0), "", MP.MP_BASE_COLOR)
MEL.connect_material_property(chan(m, c1, False, False, False, True, 100), "", MP.MP_OPACITY)
MEL.connect_material_property(chan(m, c2, True, True, True, False, 400), "", MP.MP_EMISSIVE_COLOR)
MEL.connect_material_property(chan(m, c2, False, False, False, True, 500), "", MP.MP_ROUGHNESS)
done(m, "M_FleshState")

# ---------------------------------------------------------------- the wound
m = fresh("M_Wound")
m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
uv = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, -200)
P = {k: scalar(m, k, v, i * 90) for i, (k, v) in enumerate([("Seed", 0.0), ("Kind", 0.0), ("Grow", 1.0)])}
ins = dict(UV=uv, **P)
# Kind 0: a bite (ragged round hole, torn rim), 1: a cut (a lens along U, gaping), 2: a trickle (down U, a bead at the end)
W = """
struct S { N n; float sd, kd, gr;
 float d(float2 q){ float w=n.f(q*2.2+sd)*.55-.27, w2=n.f(q*7+sd*3)*.22-.11;
  if(kd<.5) return length(q)*1.35+w+w2;
  if(kd<1.5){ float x=q.x*1.06; float hf=.34*pow(saturate(1-x*x),.75)*(.75+.5*n.v(float2(q.x*3+sd,1))); return abs(q.y+.05*sin(q.x*4+sd))/max(hf,.001)*.62+w2*.6; }
  float x=(q.x+1)*.5; float wd=(.16+.10*n.v(float2(x*7+sd,2)))*(1+.9*smoothstep(gr-.12,gr-.02,x)); float c=.18*(n.v(float2(x*3.2+sd,9))-.5); return x>gr?9:abs(q.y+c)/wd; }
 float ht(float2 q){ float v=d(q); if(kd>1.5) return .35*sqrt(saturate(1-v*v)); float hole=smoothstep(.62,.12,v), rim=smoothstep(1.0,.72,v)*smoothstep(.45,.70,v); return rim*.30-hole*.95+.05*n.f(q*14+sd)*smoothstep(1,.6,v); } } s;
s.n=n; s.sd=Seed; s.kd=Kind; s.gr=Grow;
float2 q=(UV-.5)*2; float v=s.d(q); float g=n.f(q*9+Seed), fi=n.v(float2(q.y*26+Seed,q.x*5));
"""
c1 = custom(m, W + """
if(Kind>1.5){ float o=smoothstep(1.0,.75,v); return float4(lerp(float3(.13,.003,.003),float3(.24,.008,.006),g),o*.94); }
float3 deep=float3(.028,.001,.001), meat=lerp(float3(.20,.008,.007),float3(.42,.045,.035),smoothstep(.35,.75,fi)), fat=float3(.62,.33,.17);
float3 c=lerp(deep,meat,smoothstep(.10,.50,v)); c=lerp(c,fat,smoothstep(.55,.66,v)*smoothstep(.82,.70,v)*step(.42,g)); c=lerp(c,float3(.30,.012,.010),smoothstep(.74,.86,v));
float o=smoothstep(1.02,.86,v); float halo=smoothstep(1.7,1.0,v)*.38*(.5+g); c=lerp(float3(.20,.02,.03),c,o);
return float4(c,max(o*.985,halo));""", ins, 0)
c2 = custom(m, W + "float e=.018; float3 nn=float3(-(s.ht(q+float2(e,0))-s.ht(q-float2(e,0))),-(s.ht(q+float2(0,e))-s.ht(q-float2(0,e))),2*e*.9); return float4(normalize(nn),(Kind>1.5||v<1.0)?lerp(.05,.28,g):.55);", ins, 400)
MEL.connect_material_property(chan(m, c1, True, True, True, False, 0), "", MP.MP_BASE_COLOR)
MEL.connect_material_property(chan(m, c1, False, False, False, True, 100), "", MP.MP_OPACITY)
MEL.connect_material_property(chan(m, c2, True, True, True, False, 400), "", MP.MP_NORMAL)
MEL.connect_material_property(chan(m, c2, False, False, False, True, 500), "", MP.MP_ROUGHNESS)
sp = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -200, 600); sp.set_editor_property("r", 0.75)
MEL.connect_material_property(sp, "", MP.MP_SPECULAR)
done(m, "M_Wound")
