"""UE 5.9 editor authoring for the service annex. No apartment packages are saved."""
import asyncio
from pathlib import Path

import unreal as ue

from .architecture import architecture
from .geometry import Mesh
from .props import furnish
from .fixtures import fixtures
from .thresholds import thresholds

ROOT = '/Game/Tower/Environment/Backrooms'
PROJECT = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
ASSETS = ue.EditorAssetLibrary
TOOLS = ue.AssetToolsHelpers.get_asset_tools()
MEL = ue.MaterialEditingLibrary
PROP = ue.MaterialProperty
SOURCE = PROJECT / 'Saved' / 'Backrooms' / 'Textures'
SURFACES = ('Wallpaper', 'Carpet', 'Acoustic')
# Reflectance in sRGB, roughness, metallic, emissive multiplier.
PAINT = {
    'Iron': ('423d32', .58, .24, 0), 'Skirt': ('766344', .65, .04, 0),
    'Brass': ('ae884b', .44, .6, 0), 'Paint': ('d6cdb1', .53, .06, 0),
    'Grid': ('b2ac92', .54, .18, 0), 'Steel': ('b6b5ab', .42, .66, 0),
    'Void': ('1a1914', .74, 0, 0), 'Khaki': ('7f805f', .49, .12, 0),
    'Wood': ('996139', .54, .01, 0), 'Card': ('b68a55', .92, 0, 0),
    'Tape': ('dec28b', .34, 0, 0), 'Paper': ('e4dfc8', .86, 0, 0),
    'Rust': ('a44025', .57, .12, 0), 'Teal': ('3c716a', .51, 0, 0),
    'Bottle': ('4b93a0', .19, .06, 0), 'Signal': ('6dffab', .26, 0, 7),
    'Screen': ('17312a', .15, .13, .12), 'Tube': ('fffee0', .37, 0, 65),
    'OldTube': ('ffe08c', .43, 0, 22), 'Red': ('ff391b', .32, 0, 1.4),
}


def catalog():
    meshes = {}

    def add(name, collision):
        if name in meshes:
            raise ValueError(name)
        meshes[name] = Mesh(name, collision)
        return meshes[name]

    architecture(add)
    furnish(add)
    fixtures(add)
    thresholds(add)
    return meshes


def color(rgb, power=1):
    def linear(c):
        return c/12.92 if c <= .04045 else ((c+.055)/1.055)**2.4
    return ue.LinearColor(*(linear(c/255)*power for c in bytes.fromhex(rgb)), 1)


def save(asset):
    if not ASSETS.save_loaded_asset(asset, False):
        raise RuntimeError(f'Failed to save {asset}')


def tex_name(key, channel):
    return f'T_BR_{key}_{channel}'


async def import_surfaces():
    tasks = []
    for key in SURFACES:
        for channel in 'CNR':
            name = tex_name(key, channel)
            source = SOURCE / (name + '.png')
            if not source.is_file():
                raise FileNotFoundError(source)
            task = ue.AssetImportTask()
            task.set_editor_properties(dict(filename=str(source), destination_path=ROOT+'/Textures',
                                            automated=True, replace_existing=True, save=False))
            tasks.append((task, channel, name))
    TOOLS.import_asset_tasks([task for task, _, _ in tasks])
    for task, channel, name in tasks:
        objects = task.get_objects()
        if len(objects) != 1 or not isinstance(objects[0], ue.Texture2D):
            raise RuntimeError(f'Expected one texture: {name}')
        texture = objects[0]
        compression = ue.TextureCompressionSettings
        texture.set_editor_properties(dict(
            compression_settings={'C': compression.TC_DEFAULT, 'N': compression.TC_NORMALMAP,
                                  'R': compression.TC_GRAYSCALE}[channel],
            srgb=channel == 'C'))
        save(texture)
        await asyncio.sleep(0)
    return len(tasks)


def load(path):
    if not ASSETS.does_asset_exist(path):
        raise RuntimeError('Missing '+path)
    return ue.load_asset(path)


def material_asset(name, cls, factory):
    path = ROOT+'/Materials'
    if ASSETS.does_asset_exist(path+'/'+name):
        return load(path+'/'+name)
    obj = TOOLS.create_asset(name, path, cls, factory())
    if not obj:
        raise RuntimeError('Could not create '+name)
    return obj


def texture(key, channel):
    return load(ROOT+'/Textures/'+tex_name(key, channel))


def master(textured):
    mat = material_asset('M_BR_Surface' if textured else 'M_BR_Paint', ue.Material, ue.MaterialFactoryNew)
    MEL.delete_all_material_expressions(mat)

    def node(cls, x, y, **props):
        expr = MEL.create_material_expression(mat, cls, x, y)
        if props:
            expr.set_editor_properties(props)
        return expr

    def output(expr, prop, socket=''):
        if not MEL.connect_material_property(expr, socket, prop):
            raise RuntimeError(f'Unconnected property {prop}')

    vector = ue.MaterialExpressionVectorParameter
    scalar = ue.MaterialExpressionScalarParameter
    if textured:
        samplers = ue.MaterialSamplerType

        def sample(channel, y, sampler):
            return node(ue.MaterialExpressionTextureSampleParameter2D, -740, y, parameter_name=channel,
                        texture=texture('Wallpaper', channel), sampler_type=sampler)

        pigment = sample('C', -420, samplers.SAMPLERTYPE_COLOR)
        tint = node(vector, -740, -70, parameter_name='Tint', default_value=color('ffffff'))
        product = node(ue.MaterialExpressionMultiply, -320, -220)
        if not (MEL.connect_material_expressions(pigment, 'RGB', product, 'A')
                and MEL.connect_material_expressions(tint, '', product, 'B')):
            raise RuntimeError('Missing base color connection')
        output(product, PROP.MP_BASE_COLOR)
        output(sample('N', 530, samplers.SAMPLERTYPE_NORMAL), PROP.MP_NORMAL, 'RGB')
        output(sample('R', 190, samplers.SAMPLERTYPE_LINEAR_GRAYSCALE), PROP.MP_ROUGHNESS, 'R')
    else:
        output(node(vector, -420, -240, parameter_name='Paint', default_value=color('dddddd')),
               PROP.MP_BASE_COLOR)
        output(node(scalar, -420, 0, parameter_name='Metal', default_value=0.), PROP.MP_METALLIC)
        output(node(scalar, -420, 170, parameter_name='Rough', default_value=.6), PROP.MP_ROUGHNESS)
        output(node(vector, -420, 340, parameter_name='Glow', default_value=color('000000')),
               PROP.MP_EMISSIVE_COLOR)
    errors = MEL.recompile_material(mat)
    if errors:
        raise RuntimeError(str(errors))
    save(mat)
    return mat


async def materials():
    for textured in (False, True):
        parent = master(textured)
        for name in (SURFACES if textured else PAINT):
            mat = material_asset('MI_BR_'+name, ue.MaterialInstanceConstant,
                                 ue.MaterialInstanceConstantFactoryNew)
            MEL.set_material_instance_parent(mat, parent)
            if textured:
                for channel in 'CNR':
                    MEL.set_material_instance_texture_parameter_value(mat, channel, texture(name, channel))
            else:
                rgb, rough, metal, glow = PAINT[name]
                MEL.set_material_instance_vector_parameter_value(mat, 'Paint', color(rgb))
                MEL.set_material_instance_vector_parameter_value(mat, 'Glow', color(rgb, glow))
                MEL.set_material_instance_scalar_parameter_value(mat, 'Rough', rough)
                MEL.set_material_instance_scalar_parameter_value(mat, 'Metal', metal)
            MEL.update_material_instance(mat)
            save(mat)
            await asyncio.sleep(0)
    return len(PAINT)+len(SURFACES)+2


def mesh_path(name):
    return ROOT+'/Meshes/SM_BR_'+name


def make_mesh(data, palette):
    source = ue.DynamicMesh()
    count = 0
    for index, (vertices, normals, uv, triangles) in enumerate(data.sections.values()):
        buf = ue.GeometryScriptSimpleMeshBuffers()
        buf.vertices = [ue.Vector(*p) for p in vertices]
        buf.normals = [ue.Vector(*v) for v in normals]
        buf.uv0 = [ue.Vector2D(*t) for t in uv]
        buf.triangles = [ue.IntVector(*t) for t in triangles]
        source.append_buffers_to_mesh(buf, index)
        count += len(triangles)
    path = mesh_path(data.name)
    if ASSETS.does_asset_exist(path):
        asset = load(path)
    else:
        options = ue.GeometryScriptCreateNewStaticMeshAssetOptions()
        options.enable_recompute_tangents = True
        asset, outcome = ue.GeometryScript_NewAssetUtils.create_new_static_mesh_asset_from_mesh(
            source, path, options)
        if not asset or outcome != ue.GeometryScriptOutcomePins.SUCCESS:
            raise RuntimeError('Could not create '+path)

    options = ue.GeometryScriptCopyMeshToAssetOptions()
    options.enable_recompute_tangents = True
    options.replace_materials = True
    options.new_materials = [palette[name] for name in data.sections]
    options.new_material_slot_names = list(data.sections)
    _, outcome = ue.GeometryScript_AssetUtils.copy_mesh_to_static_mesh(
        source, asset, options, ue.GeometryScriptMeshWriteLOD(), False)
    if outcome != ue.GeometryScriptOutcomePins.SUCCESS:
        raise RuntimeError('Could not assign sections for '+path)
    editor = ue.get_editor_subsystem(ue.StaticMeshEditorSubsystem)
    editor.remove_collisions(asset)
    if data.collision != 'none':
        editor.add_simple_collisions(asset, ue.ScriptCollisionShapeType.BOX)
    if (asset.get_num_triangles(0) != count or asset.get_num_sections(0) != len(data.sections)
            or editor.get_simple_collision_count(asset) != int(data.collision != 'none')
            or any(asset.get_material(i) != palette[key] for i, key in enumerate(data.sections))):
        raise RuntimeError(f'{path} invalid sections, triangles or collision: '
                           f'{asset.get_num_sections(0)} {asset.get_num_triangles(0)} '
                           f'{editor.get_simple_collision_count(asset)}')
    save(asset)
    return count


async def meshes(only=None):
    palette = {name: load(ROOT+'/Materials/MI_BR_'+name) for name in (*PAINT, *SURFACES)}
    stats = {}
    for name, data in catalog().items():
        if only is None or name in only:
            stats[name] = make_mesh(data, palette)
            await asyncio.sleep(0)
    return stats

