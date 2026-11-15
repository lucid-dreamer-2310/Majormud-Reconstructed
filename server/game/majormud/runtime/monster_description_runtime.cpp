#include "monster_description_runtime.hpp"
#include "host_text.hpp"

#include "description_output.hpp"
#include "monster_methods.hpp"
#include "native_content_runtime.hpp"
#include "original_ability_names.hpp"

namespace wccmmud::runtime
{
    namespace
    {

        class MonsterDescriptionAdapter final : public DescriptionOutput<MonsterDescriptionRuntime>,
                                                public MonsterRecords
        {
            public:
                MonsterDescriptionAdapter(const DatStore &data, const KnownMonsterRecord &known, std::int32_t hitPoints)
                    : content_(data), known_(known)
                {
                    monster_.number = 1; // A session-local arena instance.
                    monster_.templateId = known.number;
                    monster_.levelAt08 = known.levelAt58;
                    monster_.currentHealthAt18 = static_cast<std::int16_t>(hitPoints);
                    monster_.maximumHealthAt104 = known.maximumHitPointsAt78;
                    std::memcpy(monster_.name, known.name, sizeof(monster_.name));
                    // TODO: active effects/equipment must come from the monster lifecycle
                    // when the runtime replaces its current session-local arena model.
                }

                const MonsterRecord *get_monster_data(std::uint32_t number) override
                {
                    return number == monster_.number ? &monster_ : nullptr;
                }

                const KnownMonsterRecord *get_known_monster_data(std::uint32_t number) override
                {
                    return number == known_.number ? &known_ : nullptr;
                }

                bool diagnosticsEnabled(int) const override
                {
                    return false;
                }

                std::string_view abilityName(std::uint16_t ability) const override
                {
                    return originalAbilityName(ability);
                }

                void depad(char *field) override
                {
                    depadText(field);
                }

                void displayLongText(std::uint32_t number, const char *substitution) override
                {
                    DescriptionOutput<LongTextRuntime> output;
                    display_LONG_text(number, substitution, content_, output);
                    append(output.output());
                }

                NativeContent &content()
                {
                    return content_;
                }

            private:
                NativeContent content_;
                KnownMonsterRecord known_{};
                MonsterRecord monster_{};
        };

    } // namespace

    std::string renderMonsterDescriptionRaw(const DatStore &data, const MonsterDefinition &definition,
                                            std::int32_t hitPoints, MessageCache *sharedMessages)
    {
        KnownMonsterRecord known{};
        if (!data.copyRecord(static_cast<std::uint32_t>(definition.number), known) || known.maximumHitPointsAt78 <= 0)
        {
            return "The monster description record is unavailable.\r";
        }
        MonsterDescriptionAdapter runtime(data, known, hitPoints);
        MessageCache messages(30, runtime.content());
        display_monster_desc(1, runtime, runtime.content(), runtime.content(),
                             sharedMessages ? *sharedMessages : messages, runtime);
        return runtime.output();
    }

} // namespace wccmmud::runtime
