//
// Created by Monika on 04.12.2026.
//

#ifndef SR_ENGINE_GRAPHICS_ANIMATION_BLEND_SPACE_NODES_H
#define SR_ENGINE_GRAPHICS_ANIMATION_BLEND_SPACE_NODES_H

#include <Graphics/Animations/AnimationPoseNode.h>
#include <Graphics/Animations/AnimationState.h>

#include <Utils/Resources/AssetSlot.h>
#include <Utils/Math/Vector2.h>

namespace SR_ANIMATIONS_NS {
    struct SR_GRAPHICS_DLL_API AnimationBlendSample : public SR_UTILS_NS::Serializable {
        SR_STRUCT()
    public:
        AnimationBlendSample();

    public:
        /// @property @hideAssetData
        SR_UTILS_NS::AssetSlot clip;
        /// @property @tooltip(Координаты точки; Y используется только в 2D)
        SR_MATH_NS::FVector2 position;
        /// @property @drag(0.01f) @range(0.f, 1.f) @tooltip(Сдвиг нормализованного времени клипа относительно общей фазы: выравнивает опорную ногу разных клипов)
        float_t phaseOffset = 0.f;

    };

    class SR_GRAPHICS_DLL_API AnimationBlendSpaceRuntime final : public AnimationNodeRuntime {
    public:
        void Reset() override;

    public:
        SR_UTILS_NS::Vector<SR_UTILS_NS::RawPointerHolder<AnimationClipStateRuntime>> samples;
        SR_UTILS_NS::Vector<float_t> weights;
        /// индексы точек по возрастанию X для 1D, пересортировываются при каждом вычислении весов
        SR_UTILS_NS::Vector<uint32_t> order;
        /// нормализованное время, общее для всех точек
        float_t phase = 0.f;
        /// продвижение за кадр, предложенное группе синхронизации; по нему ставятся точки, если узел сам лидер
        AnimationSyncRange range;
        /// точка с наибольшим весом: её события срабатывают, по её меткам выравниваются остальные
        uint32_t leader = SR_ID_INVALID;
        float_t weight = 0.f;
        uint64_t eventsFrame = SR_UINT64_MAX;

    };

    /// Смешивание клипов по координатам входов. Если у точки с наибольшим весом есть метки синхронизации, остальные точки
    /// выравниваются по тем же парам соседних меток, иначе все клипы играют с общим нормализованным временем.
    /// События клипа даёт только точка с наибольшим весом
    /// @abstract
    class SR_GRAPHICS_DLL_API AnimationBlendSpaceNode : public AnimationPoseNode {
        SR_CLASS()
        using Super = AnimationPoseNode;
    public:
        SR_NODISCARD AnimationNodeRuntime::Ptr CreateRuntime() const override;
        void Prepare(const UpdateContext& context) const override;
        void Update(const AnimationNodeContext& context, float_t weight) const override;
        SR_NODISCARD bool Evaluate(const AnimationNodeContext& context, AnimationPose& pose) const override;

        SR_NODISCARD SR_UTILS_NS::Vector<AnimationBlendSample>& GetSamples() noexcept { return m_samples; }
        SR_NODISCARD const SR_UTILS_NS::Vector<AnimationBlendSample>& GetSamples() const noexcept { return m_samples; }
        void SetSyncGroup(SR_UTILS_NS::StringAtom group) noexcept { m_syncGroup = group; }

        static void SortByX(const SR_UTILS_NS::Vector<AnimationBlendSample>& samples, SR_UTILS_NS::Vector<uint32_t>& order);
        /// Веса точек по X: линейно между соседними по X точками, за краями - крайняя точка
        static void ComputeWeights1D(const SR_UTILS_NS::Vector<AnimationBlendSample>& samples, const SR_UTILS_NS::Vector<uint32_t>& order, float_t x, SR_UTILS_NS::Vector<float_t>& weights);
        /// Веса точек по (X, Y) методом gradient band (freeform cartesian), сумма весов 1
        static void ComputeWeights2D(const SR_UTILS_NS::Vector<AnimationBlendSample>& samples, const SR_MATH_NS::FVector2& point, SR_UTILS_NS::Vector<float_t>& weights);

    protected:
        virtual void ComputeWeights(const AnimationNodeContext& context, AnimationBlendSpaceRuntime& runtime) const { }

    private:
        /// Нормализованное время точки в начале кадра: последнее поставленное, если точка играла в прошлом кадре, иначе по фазе
        SR_NODISCARD float_t GetSamplePreviousPhase(const UpdateContext& context, const AnimationBlendSpaceRuntime& runtime, uint32_t index) const;

    protected:
        /// @property
        SR_UTILS_NS::Vector<AnimationBlendSample> m_samples;
        /// @property @drag(0.01f) @tooltip(Множитель скорости)
        float_t m_speed = 1.f;
        /// @property @tooltip(Узлы одной группы играют с нормализованным временем узла с наибольшим весом)
        SR_UTILS_NS::StringAtom m_syncGroup;

    };

    /// Пин 0 - X
    /// @category(Blends)
    class SR_GRAPHICS_DLL_API AnimationBlendSpace1DNode final : public AnimationBlendSpaceNode {
        SR_CLASS()
        using Super = AnimationBlendSpaceNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Blend Space 1D"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

    protected:
        void ComputeWeights(const AnimationNodeContext& context, AnimationBlendSpaceRuntime& runtime) const override;

    };

    /// Пин 0 - X, пин 1 - Y
    /// @category(Blends)
    class SR_GRAPHICS_DLL_API AnimationBlendSpace2DNode final : public AnimationBlendSpaceNode {
        SR_CLASS()
        using Super = AnimationBlendSpaceNode;
    public:
        SR_NODISCARD SR_UTILS_NS::StringAtom GetTitle() const override { return "Blend Space 2D"; }
        void GetPins(SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& inputs, SR_UTILS_NS::Vector<SR_FLUX_NS::FluxNativePin>& outputs) const override;

    protected:
        void ComputeWeights(const AnimationNodeContext& context, AnimationBlendSpaceRuntime& runtime) const override;

    };
}

#endif //SR_ENGINE_GRAPHICS_ANIMATION_BLEND_SPACE_NODES_H
