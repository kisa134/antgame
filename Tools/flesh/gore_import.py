# v15.17: /Game/Mess/M_Meat (the section of a cut, bones, guts), /Game/Mess/M_Organ + instances, the organs and tools of gore_build.py, and the skins' triangles kept for the CPU.
# Run: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<path>/gore_import.py" -unattended -nosplash -AllowCommandletRendering
import unreal, os, glob
src = open(os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools", "flesh", "make_flesh_materials.py"), encoding="utf-8").read().split("# ---------------------------------------------------------------- the overlay")[0]
exec(src)
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()); SRC = os.path.join(PROJ, "SourceArt", "Home"); DST = "/Game/Home"

def wire(m, c1, c2, sss):
    MEL.connect_material_property(chan(m, c1, True, True, True, False, 0), "", MP.MP_BASE_COLOR)
    MEL.connect_material_property(chan(m, c1, False, False, False, True, 100), "", MP.MP_ROUGHNESS)
    MEL.connect_material_property(chan(m, c2, True, True, True, False, 400), "", MP.MP_NORMAL)
    sp = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -200, 600); sp.set_editor_property("r", 0.62); MEL.connect_material_property(sp, "", MP.MP_SPECULAR)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_SUBSURFACE); m.set_editor_property("two_sided", True)
    s = MEL.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -200, 700); s.set_editor_property("constant", unreal.LinearColor(*sss)); MEL.connect_material_property(s, "", MP.MP_SUBSURFACE_COLOR)
    o = MEL.create_material_expression(m, unreal.MaterialExpressionConstant, -200, 800); o.set_editor_property("r", 0.82); MEL.connect_material_property(o, "", MP.MP_OPACITY)

m = fresh("M_Meat")
uv = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, -200)
u1 = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, -100); u1.set_editor_property("coordinate_index", 1)
vc = MEL.create_material_expression(m, unreal.MaterialExpressionVertexColor, -900, 0)
ins = dict(UV=uv, Q=u1, VC=vc)
# VC: r the kind (0 one bone, 1 two, 2 the trunk, 3 the neck, 4 the head, 5 meat, 6 gut and organ, 7 bone), g the mean radius (cm/8 of 32), Q: centimetres on the cut
MEAT = """
struct M { N n; float kd, mr;
 float2 cell(float2 p){ float2 i=floor(p),f=frac(p); float a=8,b=8; for(int y=-1;y<=1;y++)for(int x=-1;x<=1;x++){ float2 g=float2(x,y); float2 o=float2(n.h(i+g),n.h(i+g+17.3)); float d=length(g+o-f); if(d<a){b=a;a=d;} else if(d<b) b=d; } return float2(a,b-a); }
 float ht(float2 q,float2 uv){ if(kd>6.5) return n.f(q*3+uv*9)*.10; if(kd>5.5) return n.f(q*1.7)*.35+smoothstep(.5,.8,n.f(q*.8+3))*.2; float2 c=cell(q*1.25+n.f(q*.9)*.9); float2 d=cell(q*4.5); return (smoothstep(.02,.22,c.y)*.5+smoothstep(.0,.3,d.y)*.22+n.f(q*6)*.16)*(kd>3.5&&kd<4.5&&uv.y<.80?1.4:1); }
} s; s.n=n; s.kd=floor(VC.r*255.0/28.0); s.mr=max(VC.g*255.0/8.0,.6);
float2 q=Q; float fr=UV.y; float k=s.kd;
"""
c1 = custom(m, MEAT + """
float g=n.f(q*2.3+5), g2=n.f(q*9+1); float3 c; float ro=.22+.25*g2;
float2 big=s.cell(q*1.25+n.f(q*.9)*.9), fib=s.cell(q*4.5);
float3 mus=lerp(float3(.155,.010,.009),float3(.34,.032,.026),saturate(g*1.1+fib.x*.35-.15)); mus=lerp(float3(.50,.27,.20),mus,smoothstep(.02,.13,big.y)); mus=lerp(mus*.62,mus,smoothstep(0,.18,fib.y));
if(k>6.5){ float in0=smoothstep(.55,.92,UV.y+.12*g2); c=lerp(float3(.72,.60,.44),float3(.38,.09,.045),in0); c=lerp(c,float3(.30,.03,.02),smoothstep(.55,.72,g)*.7); return float4(c,.35); }
if(k>5.5){ float v=smoothstep(.055,.0,abs(n.f(q*.75+2)-.5)); c=lerp(float3(.52,.22,.17),float3(.62,.34,.25),g); c=lerp(c,float3(.30,.02,.05),v*.75); c=lerp(c,float3(.26,.010,.010),smoothstep(.56,.70,n.f(q*.33+9))*.8); return float4(c,.10+.14*g2); }
c=mus; float thick=k>1.5&&k<2.5?1.9:k>3.5&&k<4.5?.35:.28+.07*s.mr; float ed=(1-fr)*s.mr; thick*=.65+.7*n.f(float2(UV.x*14,3));
if(k>1.5&&k<2.5){ // the trunk: a wet cavity, ribs in its wall
  float wall=smoothstep(.66,.74,fr+.03*(g-.5)); float3 cav=lerp(float3(.045,.003,.003),float3(.26,.045,.035),g*g2*1.6); cav=lerp(cav,float3(.42,.20,.14),smoothstep(.62,.72,g)*.5); c=lerp(cav,c,wall); ro=lerp(.10,ro,wall);
  float ra=abs(frac(UV.x*11+.15)-.5)*2; float rib=smoothstep(.34,.26,length(float2(ra,(fr-.775)*13))); c=lerp(c,lerp(float3(.74,.62,.45),float3(.36,.06,.04),smoothstep(.16,.06,length(float2(ra,(fr-.775)*13)))),rib); }
if(k>2.5&&k<3.5){ float d=length(q); float3 vb=lerp(float3(.75,.64,.47),float3(.42,.12,.07),smoothstep(.5,.75,g2+.2*g)); c=lerp(c,vb,smoothstep(1.75,1.55,d+.35*(g-.5))); c=lerp(c,float3(.66,.55,.42),smoothstep(.62,.45,d));
  float2 t=q-float2(2.9,.3); float td=length(t); c=lerp(c,float3(.70,.52,.42),smoothstep(1.25,1.12,td)); c=lerp(c,float3(.03,.003,.003),smoothstep(.95,.85,td)); }
if(k>3.5&&k<4.5){ float br=smoothstep(.815,.795,fr); float2 gy=s.cell(q*1.0+n.f(q*1.3)*1.6); float3 bc=lerp(float3(.30,.05,.05),lerp(float3(.62,.36,.31),float3(.70,.47,.40),g2),smoothstep(.02,.16,gy.y)); c=lerp(c,bc,br); float sk=smoothstep(.80,.82,fr)*smoothstep(.93,.91,fr); c=lerp(c,lerp(float3(.78,.68,.51),float3(.45,.14,.08),step(.6,g2)*.6),sk); }
float fat=smoothstep(thick,thick*.78,ed); float3 fc=lerp(float3(.70,.47,.22),float3(.78,.60,.34),g2); fc=lerp(fc,float3(.45,.10,.05),smoothstep(.56,.70,g)*.55); c=lerp(c,fc,fat*(k>5?.6:1)); ro=lerp(ro,.30,fat);
c=lerp(c,float3(.55,.24,.17),smoothstep(.20,.10,ed));
float wet=smoothstep(.50,.66,n.f(q*.62+11)); c=lerp(c,float3(.17,.004,.004),wet*.72); ro=lerp(ro,.07,wet);
return float4(c,ro);""", ins, 0)
c2 = custom(m, MEAT + "float e=.05; float a=s.ht(q+float2(e,0),UV)-s.ht(q-float2(e,0),UV), b=s.ht(q+float2(0,e),UV)-s.ht(q-float2(0,e),UV); float3 nn=normalize(float3(-a,-b,2*e*4.5)); return float4(nn,1);", ins, 400)
wire(m, c1, c2, (.42, .03, .02))
done(m, "M_Meat")

m = fresh("M_Organ")
wp = MEL.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, -900, -200)
def col(n_, v, y):
    e = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -900, y); e.set_editor_property("parameter_name", n_); e.set_editor_property("default_value", unreal.LinearColor(*v)); return e
ins = dict(UV=wp, A=col("A", (.3, .03, .03, 1), 0), B=col("B", (.45, .12, .1, 1), 150), Vein=scalar(m, "Vein", .5, 300))
O = "float2 q=UV*7; float g=n.f(q), g2=n.f(q*5+3), v=smoothstep(.05,0,abs(n.f(q*.9+n.f(q*2)*.6+4)-.5))*Vein;"
c1 = custom(m, O + "float3 c=lerp(A.rgb,B.rgb,saturate(g*1.2-.1)); c=lerp(c,c*.55,smoothstep(.55,.7,g2)*.4); c=lerp(c,float3(.20,.008,.03),v*.8); float w=smoothstep(.5,.64,n.f(q*.45+8)); c=lerp(c,float3(.16,.004,.004),w*.55); return float4(c,lerp(.10+.16*g2,.05,w));", ins, 0)
c2 = custom(m, O + "float e=.02; float a=n.f((UV+float2(e,0))*26)-n.f((UV-float2(e,0))*26), b=n.f((UV+float2(0,e))*26)-n.f((UV-float2(0,e))*26); return float4(normalize(float3(-a*.45,-b*.45,1)),1);", ins, 400)
wire(m, c1, c2, (.40, .04, .03))
done(m, "M_Organ")
OM = unreal.load_asset("/Game/Mess/M_Organ")
LOOK = {"HM_OrgHeart": ((.24, .014, .012), (.42, .07, .05), .6), "HM_OrgVessel": ((.46, .12, .10), (.60, .30, .24), .2), "HM_OrgFat": ((.62, .42, .18), (.72, .55, .30), 0), "HM_OrgLiver": ((.13, .013, .010), (.22, .032, .020), .15), "HM_OrgGall": ((.09, .13, .02), (.16, .20, .05), .1),
        "HM_OrgStomach": ((.50, .22, .17), (.62, .35, .26), .8), "HM_OrgLung": ((.50, .16, .15), (.64, .30, .27), .35), "HM_OrgKidney": ((.20, .022, .015), (.32, .05, .035), .2), "HM_OrgBrain": ((.56, .30, .26), (.68, .45, .39), .55)}
MI = {}
def inst(name, parent):
    p = DST + "/" + name
    if EAL.does_asset_exist(p): EAL.delete_asset(p)
    mi = AT.create_asset(name, DST, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew()); MEL.set_material_instance_parent(mi, parent); return mi
for k, (a, b, v) in LOOK.items():
    mi = inst("MI_" + k, OM); MEL.set_material_instance_vector_parameter_value(mi, "A", unreal.LinearColor(*a, 1)); MEL.set_material_instance_vector_parameter_value(mi, "B", unreal.LinearColor(*b, 1)); MEL.set_material_instance_scalar_parameter_value(mi, "Vein", v); EAL.save_loaded_asset(mi); MI[k] = mi
w = inst("MI_HM_ToolWood", unreal.load_asset(DST + "/M_Home")); MEL.set_material_instance_texture_parameter_value(w, "C", unreal.load_asset(DST + "/T_HM_Paint")); MEL.set_material_instance_vector_parameter_value(w, "Tint", unreal.LinearColor(.30, .15, .06, 1))
for a, b in (("Rough", .5), ("Metal", 0), ("Tile", 1)): MEL.set_material_instance_scalar_parameter_value(w, a, b)
EAL.save_loaded_asset(w); MI["HM_ToolWood"] = w; MI["HM_Steel"] = unreal.load_asset(DST + "/MI_HM_Steel")

for f in sorted(glob.glob(os.path.join(SRC, "SM_HP_Org*.fbx")) + [os.path.join(SRC, "SM_HP_%s.fbx" % t) for t in ("Saw", "Cleaver", "Hammer")]):
    n = os.path.basename(f)[:-4]; o = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False), ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)): o.set_editor_property(k, v)
    sm = o.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("generate_lightmap_u_vs", False)): sm.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in (("filename", f), ("destination_path", DST), ("destination_name", n), ("automated", True), ("replace_existing", True), ("save", True), ("options", o)): t.set_editor_property(k, v)
    AT.import_asset_tasks([t]); mesh = unreal.load_asset(DST + "/" + n)
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        mi = MI.get(str(s.get_editor_property("material_slot_name"))) or MI.get(str(s.get_editor_property("imported_material_slot_name")))
        if mi: mesh.set_material(i, mi)
        else: unreal.log_warning("GOREIMP no look for slot %d of %s" % (i, n))
    mesh.set_editor_property("allow_cpu_access", True)
    mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
    EAL.save_loaded_asset(mesh); bb = mesh.get_bounding_box(); unreal.log("GOREIMP %s %s %s" % (n, bb.min, bb.max))
for who in ("Babka", "Dad"):
    for part in ("Body", "Face", "Outfit"):
        a = unreal.load_asset("/Game/MetaHumans/%s/Game/SK_%s_%s" % (who, who, part))
        if a: unreal.log("GOREIMP triangles of %s: %d lods, saved %s" % (a.get_name(), unreal.AntArtTools.keep_triangles(a), EAL.save_loaded_asset(a, False)))
unreal.log("GOREIMP DONE")
