"""Rebuild the v0.02 apartment sight overlay with UE's Python commandlet."""
import unreal as ue

folder = "/Game/Tower/Visibility"
name = "M_Visibility"
assets = ue.EditorAssetLibrary
edit = ue.MaterialEditingLibrary
if assets.does_asset_exist(folder + "/" + name):
    mat = ue.load_asset(folder + "/" + name)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, ue.Material, ue.MaterialFactoryNew())

mat.set_editor_property("material_domain", ue.MaterialDomain.MD_POST_PROCESS)
mat.set_editor_property("blendable_location", ue.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)


# The sight component references this material from its class defaults.
# Rooted expressions must be updated in place, one node of each type.
existing = {type(node): node for node in edit.get_material_expressions(mat)}


def node(cls, x, y, **attrs):
    expr = existing.get(cls) or edit.create_material_expression(mat, cls, x, y)
    for key, value in attrs.items():
        expr.set_editor_property(key, value)
    return expr


# Look up the *actual* surface rather than projecting the floor through walls.
# In the dark, sample memory only on a flat plane so objects behind the door
# never emboss their silhouette in the pattern when the camera moves.
inputs = {
    "SurfaceWS": node(ue.MaterialExpressionWorldPosition, -910, -360),
    "EyeWS": node(ue.MaterialExpressionCameraPositionWS, -910, -105),
    "ViewRGB": node(ue.MaterialExpressionSceneTexture, -910, 105,
                    scene_texture_id=ue.SceneTextureId.PPI_POST_PROCESS_INPUT0),
    "Sight": node(ue.MaterialExpressionTextureObjectParameter, -910, 380,
                  parameter_name="SightMask",
                  texture=ue.load_asset("/Engine/EngineResources/WhiteSquareTexture")),
    "MapScale": node(ue.MaterialExpressionScalarParameter, -910, 650,
                     parameter_name="InvWorldSize", default_value=1 / 4608.0),
}
pins = []
for key in inputs:
    pin = ue.CustomInput()
    pin.set_editor_property("input_name", key)
    pins.append(pin)

shader = node(ue.MaterialExpressionCustom, -360, 0, inputs=pins,
              description="Tower | Line of sight & exploration",
              output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, code="""
float2 uv = SurfaceWS.xy * MapScale + 0.5;
float3 beam = SurfaceWS.xyz - EyeWS.xyz;
// Evaluate wall faces on the adjoining room's side. Estimate the outward
// direction from the wall plan, independent of render resolution and TSR.
// The centre of the wall cap and unmarked surfaces (e.g. doors) stay put.
float2 dx = float2(8.0 * MapScale, 0);
float2 dy = dx.yx;
float2 outside;
outside.x = Texture2DSampleLevel(Sight, SightSampler, uv-dx, 0).b
          - Texture2DSampleLevel(Sight, SightSampler, uv+dx, 0).b;
outside.y = Texture2DSampleLevel(Sight, SightSampler, uv-dy, 0).b
          - Texture2DSampleLevel(Sight, SightSampler, uv+dy, 0).b;
uv += outside * (11.0 * MapScale);
// Four offset samples soften the diagonal doorway cuts by about one texel.
float2 offset = float2(2, 3.5) * MapScale;
float2 turn = float2(-offset.y, offset.x);
float sight = (Texture2DSampleLevel(Sight, SightSampler, uv + offset, 0).r
             + Texture2DSampleLevel(Sight, SightSampler, uv - offset, 0).r
             + Texture2DSampleLevel(Sight, SightSampler, uv + turn, 0).r
             + Texture2DSampleLevel(Sight, SightSampler, uv - turn, 0).r) * 0.25;
float2 floorXY = EyeWS.xy - (EyeWS.z / min(beam.z,-0.001)) * beam.xy;
float2 flatUV = floorXY * MapScale + 0.5;
float2 memory = Texture2DSampleLevel(Sight, SightSampler, flatUV, 0).gb;

// A fixed, staggered screen of perforations stays sharp at every zoom.
float2 px = Parameters.SvPosition.xy;
float2 grid = float2(px.x + px.y, px.x - px.y) / 9.0;
float2 d = frac(grid) - 0.5;
float hole = 1 - smoothstep(0.16, 0.32, length(d));
float rim = 1 - smoothstep(0.21, 0.38, length(d + float2(-0.065, 0.065)));
float3 shade = float3(0.068, 0.084, 0.102);
shade += memory.x * lerp(float3(0.026,0.043,0.051), float3(0.115,0.162,0.176), memory.y);
shade += 0.036 * rim;
shade *= 1.0 - hole * 0.86;
return lerp(shade, ViewRGB.rgb, smoothstep(0.02, 0.88, sight));
""")
for key, expr in inputs.items():
    if not edit.connect_material_expressions(expr, "", shader, key):
        raise RuntimeError("Missing material input " + key)
if not edit.connect_material_property(shader, "", ue.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError("Missing material output")
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError("Could not save " + name)
ue.log("TOWER_VISIBILITY_MATERIAL_OK")
