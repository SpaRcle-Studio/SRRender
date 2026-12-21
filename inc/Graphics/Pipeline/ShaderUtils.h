//
// Created by Nikita on 29.03.2021.
//

#ifndef SR_ENGINE_GRAPHICS_SHADER_UTILS_H
#define SR_ENGINE_GRAPHICS_SHADER_UTILS_H

#include <Graphics/SRSL/ShaderType.h>

#include <Utils/Common/Enumerations.h>
#include <Utils/Common/Vertices.h>

namespace SR_GTYPES_NS {
    class Texture;
    class Shader;
}

namespace SR_GRAPH_NS {
    SR_ENUM_NS_CLASS_T(MaterialStageUseType, uint8_t,
        Full,
        None,
        Uniforms,
        Samplers
    );

    SR_ENUM_NS_CLASS_T(ShaderBindResult, uint8_t,
        Failed = 0,  /// false
        Success = 1, /// true
        Duplicated,
        ReAllocated
    );

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LINE_START_POINT = "LINE_START_POINT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LINE_END_POINT = "LINE_END_POINT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LINE_COLOR = "LINE_COLOR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MODEL_MATRIX = "MODEL_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_MODEL_MATRIX = "PREVIOUS_MODEL_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_VIEW_MATRIX = "PREVIOUS_VIEW_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_PROJECTION_MATRIX = "PREVIOUS_PROJECTION_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_WORLD_ORIGIN = "PREVIOUS_WORLD_ORIGIN";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_COMPUTE_STAGE = "COMPUTE_STAGE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_FILL_CENTER = "FILL_CENTER";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SLICED_TEXTURE_BORDER = "SLICED_TEXTURE_BORDER";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SLICED_WINDOW_BORDER = "SLICED_WINDOW_BORDER";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MODEL_NO_SCALE_MATRIX = "MODEL_NO_SCALE_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKELETON_MATRICES_128 = "SKELETON_MATRICES_128";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKELETON_MATRIX_OFFSETS_128 = "SKELETON_MATRIX_OFFSETS_128";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKELETON_MATRICES_256 = "SKELETON_MATRICES_256";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKELETON_MATRIX_OFFSETS_256 = "SKELETON_MATRIX_OFFSETS_256";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKELETON_MATRICES_384 = "SKELETON_MATRICES_384";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKELETON_MATRIX_OFFSETS_384 = "SKELETON_MATRIX_OFFSETS_384";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_VIEW_MATRIX = "VIEW_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_INVERSE_VIEW_MATRIX = "INVERSE_VIEW_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SSAO_SAMPLES = "SSAO_SAMPLES";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LIGHT_SPACE_MATRIX = "LIGHT_SPACE_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_VIEW_NO_TRANSLATE_MATRIX = "VIEW_NO_TRANSLATE_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PROJECTION_MATRIX = "PROJECTION_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_INVERSE_PROJECTION_MATRIX = "INVERSE_PROJECTION_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PROJECTION_NO_FOV_MATRIX = "PROJECTION_NO_FOV_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_ORTHOGONAL_MATRIX = "ORTHOGONAL_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PIXEL_ORTHOGONAL_MATRIX = "PIXEL_ORTHOGONAL_MATRIX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_VIEW_DIRECTION = "VIEW_DIRECTION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_VIEW_POSITION = "VIEW_POSITION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CAMERA_FAR = "CAMERA_FAR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CAMERA_NEAR = "CAMERA_NEAR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TIME = "TIME";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_ASPECT = "ASPECT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_RESOLUTION = "RESOLUTION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TARGET_RESOLUTION = "TARGET_RESOLUTION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKYBOX_DIFFUSE = "SKYBOX_DIFFUSE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_DEPTH_ATTACHMENT = "DEPTH_ATTACHMENT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TEXT_RECT_X = "TEXT_RECT_X";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TEXT_RECT_Y = "TEXT_RECT_Y";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TEXT_RECT_WIDTH = "TEXT_RECT_WIDTH";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TEXT_RECT_HEIGHT = "TEXT_RECT_HEIGHT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_DIRECTIONAL_LIGHT_DIRECTION = "DIRECTIONAL_LIGHT_DIRECTION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PC_SHADOW_CASCADE_INDEX = "PC_SHADOW_CASCADE_INDEX";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CASCADE_LIGHT_SPACE_MATRICES = "CASCADE_LIGHT_SPACE_MATRICES";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CASCADE_CENTERS = "CASCADE_CENTERS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CASCADE_RADII = "CASCADE_RADII";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_RENDER_PASS_TYPE = "RENDER_PASS_TYPE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CASCADE_SPLITS = "CASCADE_SPLITS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PC_COLOR_BUFFER_MODE = "PC_COLOR_BUFFER_MODE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PC_COLOR_BUFFER_VALUE = "PC_COLOR_BUFFER_VALUE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SSAO_NOISE = "SSAO_NOISE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_RGBA_VALUE = "RGBA_VALUE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TEXT_ATLAS_SIZE = "TEXT_ATLAS_SIZE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_TEXT_ATLAS_TEXTURE = "TEXT_ATLAS_TEXTURE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_NDC_RECT = "NDC_RECT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_UI_SCALE = "UI_SCALE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_UI_PIVOT = "UI_PIVOT";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SUN_COLOR = "SUN_COLOR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SUN_INTENSITY = "SUN_INTENSITY";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_COLOR = "SKY_COLOR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_GROUND_COLOR = "GROUND_COLOR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_AMBIENT_INTENSITY = "AMBIENT_INTENSITY";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SHADOW_STRENGTH = "SHADOW_STRENGTH";

    /// Локальные источники (LightSystem::UseLocalLightUniforms, Common/local-lights.srsl), массивы по LightSystem::LOCAL_LIGHTS_MAX:
    /// позиции - xyz, w 1/R^2; цвета - rgb × сила света, w показатель затухания (0 - обратные квадраты);
    /// направления - xyz, w spotScale; параметры - spotOffset, радиус источника, множитель блика;
    /// тени - первый слой localShadowMap (-1 - без тени), размер текселя на единицу расстояния, смещения по нормали и к источнику.
    /// Матрицы слоев - LOCAL_SHADOW_MATRICES (LightSystem::LOCAL_SHADOW_LAYERS_MAX)
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_LIGHT_COUNT = "LOCAL_LIGHT_COUNT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_LIGHT_SHADOWS = "LOCAL_LIGHT_SHADOWS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_SHADOW_MATRICES = "LOCAL_SHADOW_MATRICES";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_LIGHT_POSITIONS = "LOCAL_LIGHT_POSITIONS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_LIGHT_COLORS = "LOCAL_LIGHT_COLORS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_LIGHT_DIRECTIONS = "LOCAL_LIGHT_DIRECTIONS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_LOCAL_LIGHT_PARAMS = "LOCAL_LIGHT_PARAMS";

    /// Форма мира (SR_UTILS_NS::WorldShape::GetShaderParams, Common/world-shape.srsl)
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_WORLD_SHAPE = "WORLD_SHAPE";
    /// Абсолютное начало координат (SR_UTILS_NS::FloatingOrigin), для процедурики в абсолютных координатах
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_WORLD_ORIGIN = "WORLD_ORIGIN";
    /// Ветер (SR_UTILS_NS::WorldWind, Common/wind.srsl)
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_WIND_VELOCITY = "windVelocity";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_WIND_GUSTS = "windGusts";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_WIND_MOTION = "windMotion";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_WIND_VELOCITY = "previousWindVelocity";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_WIND_GUSTS = "previousWindGusts";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PREVIOUS_WIND_MOTION = "previousWindMotion";
    /// Поворот осей сцены в инерциальные (SR_UTILS_NS::CelestialSystem), кватернион xyzw: звезды неподвижны в инерциальной системе
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_ROTATION = "SKY_ROTATION";
    /// Дальние небесные тела на небе (SkyBodies), массивы по SkyBodies::SKY_BODIES_MAX:
    /// направления - xyz от наблюдателя, w угловой радиус; звезды - xyz от тела к звезде, w полосы; цвета - rgb, a яркость;
    /// атмосферы - rgb цвет ободка, w его толщина в радиусах тела
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_BODY_COUNT = "SKY_BODY_COUNT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_BODY_DIRECTIONS = "SKY_BODY_DIRECTIONS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_BODY_STARS = "SKY_BODY_STARS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_BODY_COLORS = "SKY_BODY_COLORS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_BODY_ATMOSPHERES = "SKY_BODY_ATMOSPHERES";
    /// Опорное тело из космоса (сфера WORLD_SHAPE на небе): rgb цвет, w полосы
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CLOUDS_ZONE_COUNT = "CLOUDS_ZONE_COUNT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CLOUDS_ZONES = "CLOUDS_ZONES";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_CLOUDS_ZONE_SHAPES = "CLOUDS_ZONE_SHAPES";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_REFERENCE_BODY = "SKY_REFERENCE_BODY";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SKY_REFERENCE_VISIBILITY = "SKY_REFERENCE_VISIBILITY";
    /// Атмосфера опорного тела (Common/atmosphere.srsl): плотность, высота однородной атмосферы, дымка, 1 - задано;
    /// цвет - множители рэлеевского рассеяния
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_ATMOSPHERE_PARAMS = "ATMOSPHERE_PARAMS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_ATMOSPHERE_COLOR = "ATMOSPHERE_COLOR";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SECONDARY_LIGHT_DIRECTION = "SECONDARY_LIGHT_DIRECTION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PRIMARY_SKY_ILLUMINANCE = "PRIMARY_SKY_ILLUMINANCE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SECONDARY_SKY_ILLUMINANCE = "SECONDARY_SKY_ILLUMINANCE";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PRIMARY_DISK_COLOR = "PRIMARY_DISK_COLOR";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SECONDARY_DISK_COLOR = "SECONDARY_DISK_COLOR";
    /// x - cos углового радиуса, y - яркость диска, z - тип шейдинга (CelestialBodyShading), w - яркость звезд
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_PRIMARY_DISK_PARAMS = "PRIMARY_DISK_PARAMS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SECONDARY_DISK_PARAMS = "SECONDARY_DISK_PARAMS";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_POST_PROCESS_VIGNETTE_INTENSITY = "vignetteIntensity";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_POST_PROCESS_CHROMATIC_ABERRATION_INTENSITY = "chromaticAberrationIntensity";

    /**
     * 0 - sliced
     * 1 - filled
     */
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SPRITE_MODE = "SPRITE_MODE";

    /**
     * 0 - horizontal
     * 1 - vertical
     * 2 - radial90
     * 3 - radial180
     * 4 - radial360
     */
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SPRITE_FILL_METHOD = "SPRITE_FILL_METHOD";

    /**
     * 0 - left
     * 1 - right
     * 2 - bottom
     * 3 - top
     * 4 - bottom-left
     * 5 - top-left
     * 6 - top-right
     * 7 - bottom-right
     */
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SPRITE_FILL_ORIGIN = "SPRITE_FILL_ORIGIN";

    /// range [0..1]
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SPRITE_FILL_AMOUNT = "SPRITE_FILL_AMOUNT";

    /// 0 - disabled, 1 - enabled
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_SPRITE_FILL_CLOCKWISE = "SPRITE_FILL_CLOCKWISE";

    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_COLOR_PASS = "SR_DEFINE_COLOR_PASS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_TRANSPARENT_PASS = "SR_DEFINE_TRANSPARENT_PASS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_WEBGPU = "SR_WEBGPU";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_CASCADED_SHADOW_MAP_PASS = "SR_DEFINE_CASCADED_SHADOW_MAP_PASS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_USE_CASCADED_SHADOW_MAP = "SR_DEFINE_USE_CASCADED_SHADOW_MAP";
    /// Проход теней локальных источников: вместе с SR_DEFINE_CASCADED_SHADOW_MAP_PASS, матрицы - LOCAL_SHADOW_MATRICES
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_LOCAL_SHADOW_MAP_PASS = "SR_DEFINE_LOCAL_SHADOW_MAP_PASS";
    /// Предварительный проход глубины: как в проходе теней, тело fragment() выбрасывается и вызывается только
    /// fragment_depth_buffer_discard(), цвет не пишется
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_DEPTH_PREPASS = "SR_DEFINE_DEPTH_PREPASS";
    /// Основной проход после предварительного: участвующие шейдеры сравнивают глубину на равенство и не делают discard
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_DEPTH_PREPASSED = "SR_DEFINE_DEPTH_PREPASSED";
    /// Объявляется в самом шейдере: он участвует в предварительном проходе глубины
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEPTH_PREPASS = "SR_DEPTH_PREPASS";
    /// Проход, читающий тени локальных источников (сэмплер localShadowMap)
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_LOCAL_SHADOWS = "SR_LOCAL_SHADOWS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_MOTION_VECTORS = "SR_MOTION_VECTORS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_NORMAL = "HAS_NORMAL";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_SSS = "HAS_SSS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_METALIC = "HAS_METALIC";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_SKELETON = "HAS_SKELETON";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_ALPHA = "HAS_ALPHA";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_ROUGHNESS = "HAS_ROUGHNESS";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_DETAIL_WEIGHT = "HAS_DETAIL_WEIGHT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_DISABLE_BLENDING = "DISABLE_BLENDING";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_ALPHA_MASK = "HAS_ALPHA_MASK";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_EMISSION = "HAS_EMISSION";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_ORM = "HAS_ORM";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_HAS_HEIGHT = "HAS_HEIGHT";
    SR_INLINE SR_UTILS_NS::StringAtom SHADER_MACRO_SR_DEFINE_DISABLE_CULLING = "DISABLE_CULLING";

    SR_ENUM_NS_CLASS_T(ShaderStage, uint8_t,
        Unknown,
        All,
        Vertex,
        Fragment,
        Geometry,
        Tesselation,
        Compute,
        Raygen,
        Intersection,
        HitClosest,
        HitAny,
        MissPrimary,
        MissSecondary
    )

    SR_ENUM_NS_CLASS(LayoutBinding, Unknown = 0, Uniform, Sampler2D, Attachhment, SSBO, UnfilterableSampler2D)

    /// Размерность сэмплера. Vulkan не нуждается в этой информации (тип дескриптора одинаковый для
    /// всех сэмплеров), но WebGPU объявляет размерность вьюшки прямо в layout'е,
    /// и она обязана совпадать с типом текстуры в шейдере.
    SR_ENUM_NS_CLASS_T(SamplerDimension, uint8_t,
        Unknown = 0,
        Texture2D,
        Texture3D,
        TextureCube,
        Texture2DArray,
        Texture2DShadow,
        Texture2DArrayDepth
    )

    SR_MAYBE_UNUSED static SamplerDimension SamplerDimensionFromTypeName(SR_UTILS_NS::StringView type) {
        if (type == "sampler3D")       { return SamplerDimension::Texture3D;      }
        if (type == "samplerCube")     { return SamplerDimension::TextureCube;    }
        if (type == "sampler2DArray")  { return SamplerDimension::Texture2DArray; }
        if (type == "sampler2DArrayDepth") { return SamplerDimension::Texture2DArrayDepth; }
        if (type == "sampler2DShadow") { return SamplerDimension::Texture2DShadow;}
        return SamplerDimension::Texture2D;
    }

    SR_ENUM_NS_CLASS(PolygonMode, Unknown, Fill, Line, Point)
    SR_ENUM_NS_CLASS(CullMode, Unknown, None, Front, Back, FrontAndBack)

    SR_ENUM_NS_CLASS(PrimitiveTopology,
        Unknown,
        PointList,
        LineList,
        LineStrip,
        TriangleList,
        TriangleStrip,
        TriangleFan,
        LineListWithAdjacency,
        LineStripWithAdjacency,
        TriangleListWithAdjacency,
        TriangleStripWithAdjacency,
        PathList)

    SR_ENUM_NS_CLASS(DepthCompare,
        Unknown,
        Never,
        Less,
        Equal,
        LessOrEqual,
        Greater,
        NotEqual,
        GreaterOrEqual,
        Always)

    /// Действует только при blendEnabled. Additive и Premultiplied при нулевом выходе (src = 0)
    /// оставляют вложение нетронутым, как и Alpha при нулевой альфе.
    SR_ENUM_NS_CLASS(BlendMode, Alpha, Additive, Premultiplied)

    struct SR_GRAPHICS_DLL_API Uniform {
        LayoutBinding type = LayoutBinding::Unknown;
        ShaderStage stage = ShaderStage::Unknown;
        bool storageReadOnly = false;
        /// Заполняется только для сэмплеров и аттачментов
        SamplerDimension samplerDimension = SamplerDimension::Unknown;
        uint64_t binding = 0;
        uint64_t size = 0;
    };

    typedef SR_UTILS_NS::Vector<Uniform> UBOInfo;

    struct SR_GRAPHICS_DLL_API SRShaderPushConstant {
        uint64_t size = 0;
        uint64_t offset = 0;
    };

    struct SR_GRAPHICS_DLL_API SRShaderStageInfo {
    public:
        SR_UTILS_NS::Path path;
        SR_UTILS_NS::Vector<SRShaderPushConstant> pushConstants;

    };

    struct SR_GRAPHICS_DLL_API SRShaderCreateInfo {
    public:
        SR_NODISCARD bool Validate() const noexcept;

    public:
        SRShaderCreateInfo() = default;
        SRShaderCreateInfo(SRShaderCreateInfo&& ref) noexcept;
        SRShaderCreateInfo& operator=(SRShaderCreateInfo&& ref) noexcept;
        SRShaderCreateInfo(const SRShaderCreateInfo&) = default;
        SRShaderCreateInfo& operator=(const SRShaderCreateInfo&) = default;

        SR_UTILS_NS::Map<ShaderStage, SRShaderStageInfo> stages;

        SR_SRSL_NS::ShaderType shaderType = SR_SRSL_NS::ShaderType::Unknown;

        SR_UTILS_NS::VertexLayoutDescriptions vertexLayoutDescriptions;

        PolygonMode       polygonMode       = PolygonMode::Unknown;
        CullMode          cullMode          = CullMode::Unknown;
        DepthCompare      depthCompare      = DepthCompare::Unknown;
        PrimitiveTopology primitiveTopology = PrimitiveTopology::Unknown;

        UBOInfo uniforms;

        BlendMode blendMode = BlendMode::Alpha;

        bool blendEnabled = false;
        bool depthWrite   = false;
        bool depthTest    = false;
        bool alphaCoverage = false;
        bool colorWrite   = true;
        /// Шейдер объявил SR_DEPTH_PREPASS
        bool depthPrepass = false;

    };

    SR_MAYBE_UNUSED static CullMode InverseCullMode(CullMode cullMode) {
        switch (cullMode) {
            case CullMode::Back:
                return CullMode::Front;
            case CullMode::Front:
                return CullMode::Back;
            default:
                return cullMode;
        }
    }
}

#endif //SR_ENGINE_GRAPHICS_SHADER_UTILS_H
