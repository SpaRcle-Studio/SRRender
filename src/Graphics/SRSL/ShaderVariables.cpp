//
// Created by Monika on 26.01.2024.
//

#include <Graphics/SRSL/ShaderVariables.h>
#include <Graphics/Pipeline/ShaderUtils.h>

#include <Enum/ShaderStage.hpp>

namespace SR_SRSL_NS {
    const SR_UTILS_NS::Map<SR_UTILS_NS::StringView, SR_UTILS_NS::StringView> SR_SRSL_DEFAULT_PUSH_CONSTANTS = { /** NOLINT */
        { "PC_SHADOW_CASCADE_INDEX",           "int"        },
        { "PC_COLOR_BUFFER_MODE",              "int"        },
        { "COMPUTE_STAGE",                     "int"        },
        { "PC_COLOR_BUFFER_VALUE",             "vec3"       },
    };

    const SR_UTILS_NS::Map<SR_UTILS_NS::StringView, SR_UTILS_NS::StringView> SR_SRSL_DEFAULT_SHARED_UNIFORMS = { /** NOLINT */
        { "VIEW_MATRIX",                    "mat4"          },
        { "INVERSE_VIEW_MATRIX",            "mat4"          },
        { "PROJECTION_MATRIX",              "mat4"          },
        { "INVERSE_PROJECTION_MATRIX",      "mat4"          },
        /// камера прошлого кадра для векторов движения (SR_MOTION_VECTORS)
        { "PREVIOUS_VIEW_MATRIX",           "mat4"          },
        { "PREVIOUS_PROJECTION_MATRIX",     "mat4"          },
        { "PROJECTION_NO_FOV_MATRIX",       "mat4"          },
        { "ORTHOGONAL_MATRIX",              "mat4"          },
        { "PIXEL_ORTHOGONAL_MATRIX",        "mat4"          },
        { "VIEW_NO_TRANSLATE_MATRIX",       "mat4"          },
        { "LIGHT_SPACE_MATRIX",             "mat4"          },

        { "TIME",                           "float"         },
        { "SUN_INTENSITY",                  "float"         },
        { "SHADOW_STRENGTH",                "float"         },
        { "AMBIENT_INTENSITY",              "float"         },
        { "CAMERA_FAR",                     "float"         },
        { "CAMERA_NEAR",                    "float"         },

        { "RENDER_PASS_TYPE",               "int"           },

        { "RESOLUTION",                     "vec2"          },
        { "TARGET_RESOLUTION",              "vec2"          },
        { "ASPECT",                         "vec2"          },

        { "CASCADE_LIGHT_SPACE_MATRICES",   "mat4[4]"       },
        { "CASCADE_RADII",                  "vec4"          },
        { "CASCADE_SPLITS",                 "vec4"          },

        { "CASCADE_CENTERS",                "vec3[4]"       },
        { "DIRECTIONAL_LIGHT_DIRECTION",    "vec3"          },
        { "VIEW_POSITION",                  "vec3"          },
        { "VIEW_DIRECTION",                 "vec3"          },
        { "SUN_COLOR",                      "vec3"          },
        { "SKY_COLOR",                      "vec3"          },
        { "GROUND_COLOR",                   "vec3"          },
        { "SECONDARY_LIGHT_DIRECTION",      "vec3"          },
        { "PRIMARY_SKY_ILLUMINANCE",        "vec3"          },
        { "SECONDARY_SKY_ILLUMINANCE",      "vec3"          },
        { "PRIMARY_DISK_COLOR",             "vec3"          },
        { "SECONDARY_DISK_COLOR",           "vec3"          },
        { "PRIMARY_DISK_PARAMS",            "vec4"          },
        { "SECONDARY_DISK_PARAMS",          "vec4"          },
        { "WORLD_SHAPE",                    "vec4"          },
        { "WORLD_ORIGIN",                   "vec3"          },
        { "PREVIOUS_WORLD_ORIGIN",          "vec3"          },
        { "SKY_ROTATION",                   "vec4"          },
        /// размер массивов - RenderScene::SKY_BODIES_MAX
        { "SKY_BODY_COUNT",                 "int"           },
        { "SKY_BODY_DIRECTIONS",            "vec4[16]"      },
        { "SKY_BODY_STARS",                 "vec4[16]"      },
        { "SKY_BODY_COLORS",                "vec4[16]"      },
        { "SKY_BODY_ATMOSPHERES",           "vec4[16]"      },
        { "SKY_REFERENCE_BODY",             "vec4"          },
        { "SKY_REFERENCE_VISIBILITY",       "float"         },
        /// размер массивов - VolumetricClouds::ZONES_MAX
        { "CLOUDS_ZONE_COUNT",              "int"           },
        { "CLOUDS_ZONES",                   "vec4[16]"      },
        { "CLOUDS_ZONE_SHAPES",             "vec4[16]"      },
        { "ATMOSPHERE_PARAMS",              "vec4"          },
        { "ATMOSPHERE_COLOR",               "vec4"          },
        /// размер массивов - LightSystem::LOCAL_LIGHTS_MAX
        { "LOCAL_LIGHT_COUNT",              "int"           },
        { "LOCAL_LIGHT_POSITIONS",          "vec4[32]"      },
        { "LOCAL_LIGHT_COLORS",             "vec4[32]"      },
        { "LOCAL_LIGHT_DIRECTIONS",         "vec4[32]"      },
        { "LOCAL_LIGHT_PARAMS",             "vec4[32]"      },
        { "LOCAL_LIGHT_SHADOWS",            "vec4[32]"      },
        /// размер массива - LightSystem::LOCAL_SHADOW_LAYERS_MAX
        { "LOCAL_SHADOW_MATRICES",          "mat4[48]"      },
    };

    const SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, SR_UTILS_NS::StringAtom>& GetDefaultUniforms() {
        static const SR_UTILS_NS::Map<SR_UTILS_NS::StringAtom, SR_UTILS_NS::StringAtom> defaultUniforms = { /** NOLINT */
            { "MODEL_MATRIX",                   "mat4"          },
            { "MODEL_NO_SCALE_MATRIX",          "mat4"          },
            { "PREVIOUS_MODEL_MATRIX",          "mat4"          },

            { "SKELETON_MATRICES_128",          "mat4[128]"     },
            { "SKELETON_MATRIX_OFFSETS_128",    "mat4[128]"     },

            { "SKELETON_MATRICES_256",          "mat4[256]"     },
            { "SKELETON_MATRIX_OFFSETS_256",    "mat4[256]"     },

            { "SKELETON_MATRICES_384",          "mat4[384]"     },
            { "SKELETON_MATRIX_OFFSETS_384",    "mat4[384]"     },

            { "HALF_SIZE_NEAR_PLANE",           "vec2"          },
            { "TEXT_ATLAS_SIZE",                "vec2"          },

            { "LINE_START_POINT",               "vec3"          },
            { "LINE_END_POINT",                 "vec3"          },

            { "SSAO_SAMPLES",                   "vec4[64]"      },

            { "LINE_COLOR",                     "vec4"          },
            { "RGBA_VALUE",                     "vec4"          },
            { "SLICED_TEXTURE_BORDER",          "vec4"          },
            { "SLICED_WINDOW_BORDER",           "vec4"          },
            { "NDC_RECT",                       "vec4"          },
            { "UI_SCALE",                       "vec2"          },
            { "UI_PIVOT",                       "vec2"          },

            { "TEXT_RECT_X",                    "float"         },
            { "TEXT_RECT_Y",                    "float"         },
            { "TEXT_RECT_WIDTH",                "float"         },
            { "TEXT_RECT_HEIGHT",               "float"         },
            { "SPRITE_FILL_AMOUNT",             "float"         },

            { "FILL_CENTER",                    "int"           },
            { "SPRITE_MODE",                    "int"           },
            { "SPRITE_FILL_ORIGIN",             "int"           },
            { "SPRITE_FILL_METHOD",             "int"           },
            { "SPRITE_FILL_CLOCKWISE",          "int"           },
        };

        return defaultUniforms;
    }

    const SR_UTILS_NS::Map<SR_UTILS_NS::StringView, SR_UTILS_NS::StringView> SR_SRSL_DEFAULT_SAMPLERS = { /** NOLINT */
        { "SKYBOX_DIFFUSE",                 "samplerCube"   },
        { "TEXT_ATLAS_TEXTURE",             "sampler2D"     },
        { "SSAO_NOISE",                     "sampler2D"     },
    };

    const SR_UTILS_NS::StringView SR_SRSL_MAIN_OUT_LAYER = "COLOR_INDEX_0"; /** NOLINT */
    const uint64_t SR_SRSL_MOTION_VECTORS_OUT_LOCATION = 4;

    const SR_UTILS_NS::Set<SR_UTILS_NS::StringView> SR_SRSL_DEFAULT_OUT_LAYERS = { /** NOLINT */
        { "COLOR_INDEX_0" },
        { "COLOR_INDEX_1" },
        { "COLOR_INDEX_2" },
        { "COLOR_INDEX_3" },
        { "COLOR_INDEX_4" },
        { "COLOR_INDEX_5" },
        { "COLOR_INDEX_6" },
        { "COLOR_INDEX_7" },
        { "COLOR_INDEX_8" },
    };

    const SR_UTILS_NS::Vector<SR_UTILS_NS::StringView> SR_SRSL_DEFAULT_OUT_LAYERS_USE_MACRO = { /** NOLINT */
        { "USE_COLOR_INDEX_0" },
        { "USE_COLOR_INDEX_1" },
        { "USE_COLOR_INDEX_2" },
        { "USE_COLOR_INDEX_3" },
        { "USE_COLOR_INDEX_4" },
        { "USE_COLOR_INDEX_5" },
        { "USE_COLOR_INDEX_6" },
        { "USE_COLOR_INDEX_7" },
        { "USE_COLOR_INDEX_8" },
    };

    const SR_UTILS_NS::Map<ShaderStage, SR_UTILS_NS::StringView> SR_SRSL_ENTRY_POINTS = { /** NOLINT */
        { ShaderStage::Vertex,   "vertex"    },
        { ShaderStage::Fragment, "fragment"  },
        { ShaderStage::Compute,  "compute"   },
    };

    const SR_UTILS_NS::Map<ShaderStage, SR_UTILS_NS::StringView> SR_SRSL_STAGE_EXTENSIONS = { /** NOLINT */
        { ShaderStage::Vertex,        "vert"        },
        { ShaderStage::Fragment,      "frag"        },
        { ShaderStage::Compute,       "comp"        },
        { ShaderStage::Raygen,        "rgen"        },
        { ShaderStage::Intersection,  "rint"        },
        { ShaderStage::HitClosest,    "rchit"       },
        { ShaderStage::HitAny,        "rahit"       },
        { ShaderStage::MissPrimary  , "rmiss"       },
        { ShaderStage::MissSecondary, "rmiss"       },
    };

    const SR_UTILS_NS::Map<SR_UTILS_NS::StringView, ShaderVarType> SR_SRSL_TYPE_STRINGS = { /** NOLINT */
        { "bool",                ShaderVarType::Bool             },

        { "int",                 ShaderVarType::Int              },
        { "float",               ShaderVarType::Float            },

        { "bvec2",               ShaderVarType::BVec2            },
        { "bvec3",               ShaderVarType::BVec3            },
        { "bvec4",               ShaderVarType::BVec4            },

        { "ivec2",               ShaderVarType::IVec2            },
        { "ivec3",               ShaderVarType::IVec3            },
        { "ivec4",               ShaderVarType::IVec4            },

        { "vec2",                ShaderVarType::Vec2             },
        { "vec3",                ShaderVarType::Vec3             },
        { "vec4",                ShaderVarType::Vec4             },

        { "mat2",                ShaderVarType::Mat2             },
        { "mat3",                ShaderVarType::Mat3             },
        { "mat4",                ShaderVarType::Mat4             },

        { "sampler1D",           ShaderVarType::Sampler1D        },
        { "sampler2D",           ShaderVarType::Sampler2D        },
        { "sampler2DMS",         ShaderVarType::Sampler2D        },
        { "sampler2DArrayDepth", ShaderVarType::Sampler2D        },
        { "sampler2DArray",      ShaderVarType::Sampler2DArray   },
        { "sampler3D",           ShaderVarType::Sampler3D        },
        { "sampler1DShadow",     ShaderVarType::Sampler1DShadow  },
        { "sampler2DShadow",     ShaderVarType::Sampler2DShadow  },
        { "samplerCube",         ShaderVarType::SamplerCube      },
    };

    const SR_UTILS_NS::Map<SR_UTILS_NS::StringView, uint64_t> SR_SRSL_TYPE_SIZE_TABLE = { /** NOLINT */
        { "bool",         4         },

        { "uint",         4         },
        { "int",          4         },
        { "float",        4         },

        { "bvec2",        4 * 2     },
        { "bvec3",        4 * 3     },
        { "bvec4",        4 * 4     },

        { "ivec2",        4 * 2     },
        { "ivec3",        4 * 3     },
        { "ivec4",        4 * 4     },

        { "uvec2",        4 * 2     },
        { "uvec3",        4 * 3     },
        { "uvec4",        4 * 4     },

        { "vec2",         4 * 2     },
        { "vec3",         4 * 3     },
        { "vec4",         4 * 4     },

        { "mat2",         4 * 2 * 2 },
        { "mat3",         4 * 3 * 3 },
        { "mat4",         4 * 4 * 4 },
    };

    bool IsShaderEntryPoint(SR_UTILS_NS::StringView name) {
        for (auto&& [stage, entryPoint] : SR_SRSL_ENTRY_POINTS) {
            if (entryPoint == name) {
                return true;
            }
        }

        return false;
    }

    bool IsShaderSetting(SR_UTILS_NS::StringView name) {
        static constexpr SR_UTILS_NS::StringView settings[] = {
            "ShaderType", "PolygonMode", "CullMode", "DepthCompare", "PrimitiveTopology",
            "BlendEnabled", "BlendMode", "AlphaCoverage", "DepthWrite", "DepthTest", "VertexType"
        };

        for (auto&& setting : settings) {
            if (setting == name) {
                return true;
            }
        }

        return false;
    }

    bool IsSampler(SR_UTILS_NS::StringView type) {
        return
            type.find("ampler") != SR_UTILS_NS::StringView::npos ||
            type.find("mage2DMS") != SR_UTILS_NS::StringView::npos ||
            type.find("ubpassInput") != SR_UTILS_NS::StringView::npos;
    }

    uint64_t GetTypeSize(SR_UTILS_NS::StringView type) {
        if (IsSampler(type)) {
            SRHalt("Samplers have not size!");
            return 0;
        }

        static const SR_UTILS_NS::Map<SR_UTILS_NS::StringView, uint64_t> typeSizes = {
            { "float", 4 }, { "int", 4 },
            { "vec2", 8 }, { "ivec2", 8 },
            { "vec3", 12 }, { "ivec3", 12 },
            { "vec4", 16 }, { "ivec4", 16 },
            { "mat2", 4 * 2 * 2 }, { "mat3", 4 * 3 * 3 }, { "mat4", 4 * 4 * 4 },
        };

        if (auto&& pIt = typeSizes.find(type); pIt != typeSizes.end()) {
            return pIt->second;
        }

        return 0;
    }
}
