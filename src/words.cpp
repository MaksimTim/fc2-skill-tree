#include "words.h"

#include <atomic>
#include <iterator>

namespace SkillTree {

namespace {
    // In the order of Phrase.
    constexpr const wchar_t* kPhrases[][kLanguageCount] = {
        {L"SKILLS", L"НАВЫКИ"},  // Title
        {L"Level {}", L"Уровень {}"},  // Level
        {L"To next level: {} / {}", L"До следующего: {} / {}"},  // ToNext
        {L"Experience: {}, top level", L"Опыт: {}, уровень предельный"},  // LastLevel
        {L"Skill points: {}", L"Очки навыков: {}"},  // Points
        {L"SURVIVAL", L"ВЫЖИВАНИЕ"},  // Survival
        {L"MOVEMENT", L"ПОДВИЖНОСТЬ"},  // Movement
        {L"COMBAT", L"БОЙ"},  // Combat
        {L"SCOUTING", L"РАЗВЕДКА"},  // Scouting
        {L"Rank {} of {}", L"Ранг {} из {}"},  // Rank
        {L"from level {}", L"с {} уровня"},  // FromLevel
        {L"Learn for 1 point", L"Изучить за 1 очко"},  // Learn
        {L"Fully learned", L"Изучено полностью"},  // Learnt
        {L"First: {}", L"Сначала: {}"},  // First
        {L"Available from level {}", L"Доступно с {} уровня"},  // Available
        {L"No skill points", L"Нет очков навыков"},  // NoPoints
        {L"Click or arrows: choose    Enter: learn    Esc: close", L"Клик или стрелки: выбор    Enter: изучить    Esc: закрыть"},  // Keys
        {L"New level: {}", L"Новый уровень: {}"},  // NewLevel
        {L"Skills: press {}", L"Навыки: клавиша {}"},  // OpenWith
        {L"Kill", L"Убийство"},  // Kill
        {L"Headshot kill", L"Убийство в голову"},  // Headshot
        {L"Machete kill", L"Убийство мачете"},  // MacheteKill
        {L"Run over", L"Сбит машиной"},  // RunOver
        {L"Burnt to death", L"Убит огнём"},  // Burnt
        {L"Vehicle with enemies", L"Машина с врагами"},  // VehicleWithEnemies
        {L"Diamond case", L"Кейс с алмазами"},  // DiamondCase
        {L"Guard post scouted", L"Аванпост разведан"},  // Outpost
        {L"Safe house opened", L"Убежище открыто"},  // SafeHouse
        {L"Buddy's favor", L"Просьба напарника"},  // BuddyFavour
        {L"Story mission", L"Сюжетное задание"},  // Story
        {L"Faction mission", L"Задание фракции"},  // Faction
        {L"Buddy mission", L"Задание напарника"},  // Buddy
        {L"Assassination", L"Заказное убийство"},  // Assassination
        {L"Convoy destroyed", L"Конвой уничтожен"},  // Convoy
        {L"Underground mission", L"Задание подполья"},  // Underground
        {L"Plan subverted", L"План сорван"},  // Subversion
        {L"Mission completed", L"Задание выполнено"},  // Mission
        {L"Luck: 1 more diamond", L"Удача: ещё 1 алмаз"},  // OneMoreDiamond
        {L"Luck: 2 more diamonds", L"Удача: ещё 2 алмаза"},  // TwoMoreDiamonds
        {L"Second Wind", L"Второе дыхание"},  // SecondWind
    };
    static_assert(std::size(kPhrases) == static_cast<size_t>(Phrase::Count));

    // In the order of Skill, which the tests check: a skill put in the middle goes there in every language.
    constexpr SkillWords kSkillWords[kLanguageCount][kSkillCount] = {
        {
            {kVitality, L"Toughness",
             L"Every hit hurts you less. The health bar and syrettes work as usual.",
             {L"Damage −8%", L"Damage −16%"}},
            {kRecovery, L"Quick Recovery",
             L"A health bar you have begun to lose starts refilling sooner.",
             {L"Wait 3 seconds, not 5"}},
            {kSurgeon, L"Field Surgeon",
             L"Pulling out a bullet when badly wounded leaves you with more health.",
             {L"3 bars instead of 2", L"4 bars instead of 2"}},
            {kSecondWind, L"Second Wind",
             L"A deadly hit does not kill you but leaves you one bar of health.",
             {L"Once in 10 minutes at most"}},
            {kFireproof, L"Fire Resistance",
             L"Fire hurts you less.",
             {L"Fire damage −20%", L"Fire damage −40%", L"Fire damage −60%"}},
            {kBlastproof, L"Blast Resistance",
             L"Explosions hurt you less.",
             {L"Blast damage −15%", L"Blast damage −30%"}},
            {kImmunity, L"Immunity",
             L"Malaria attacks come less often.",
             {L"Attacks 25% rarer", L"Attacks 50% rarer"}},
            {kStamina, L"Endurance",
             L"Running, jumping and swimming tire you less.",
             {L"Stamina use −15%", L"Stamina use −30%", L"Stamina use −45%"}},
            {kRest, L"Quick Rest",
             L"Your stamina comes back faster.",
             {L"25% faster", L"50% faster"}},
            {kMovingTarget, L"Moving Target",
             L"You are harder to hurt while sprinting or sliding.",
             {L"Damage on the run −20%", L"Damage on the run −35%"}},
            {kJump, L"High Jump",
             L"You jump higher.",
             {L"Jump 20% higher", L"Jump 40% higher"}},
            {kLanding, L"Soft Landing",
             L"Falls hurt you less.",
             {L"Fall damage −30%", L"Fall damage −60%"}},
            {kSwimmer, L"Swimmer",
             L"You swim and dive faster.",
             {L"15% faster", L"30% faster"}},
            {kAdrenaline, L"Adrenaline",
             L"Every kill gives back some stamina to keep you running.",
             {L"Gives back 15% stamina", L"Gives back 30% stamina", L"Gives back 45% stamina"}},
            {kColdBlood, L"Cold Blood",
             L"A headshot kill instantly refills the health bar you have partly lost: only that one of the five.",
             {L"Refills half of what is missing", L"Refills that one bar"}},
            {kGunsmith, L"Gunsmith",
             L"Your weapons wear out more slowly as you fire and take longer to start jamming.",
             {L"Wear −20%", L"Wear −40%"}},
            {kFury, L"Fury",
             L"You are harder to hurt for 2 seconds after a machete kill.",
             {L"Damage −20%", L"Damage −40%"}},
            {kButcher, L"Butcher",
             L"A machete kill gives back health.",
             {L"Gives back one bar", L"Gives back two bars"}},
            {kPathfinder, L"Pathfinder",
             L"More experience for guard posts scouted, safe houses opened and diamond cases found.",
             {L"Experience +25%", L"Experience +50%"}},
            {kUnseen, L"Stealth",
             L"Outside a fight enemies see you worse from afar and hear your steps from closer up.",
             {L"Visibility −10%, steps 5 m", L"Visibility −20%, steps 3 m", L"Visibility −30%, steps 1 m"}},
            {kShadow, L"Shadow",
             L"Crouched, you are faster and harder to notice. Your steps are half as loud / silent, and you are recognised 1 / 2 s later.",
             {L"Speed +20%, visibility −15%", L"Speed +40%, visibility −30%"}},
            {kSilentKill, L"Silent Kill",
             L"A stealth kill with any weapon does not rouse the whole squad: the others fight only once they notice you. From stealth, the machete kills at once.",
             {L"One blow, no squad alarm"}},
            {kLuck, L"Luck",
             L"A diamond case may hold 1 or 2 more diamonds.",
             {L"Chance 30%", L"Chance 60%"}},
        },
        {
            {kVitality, L"Живучесть",
             L"Любой урон по вам слабее. Полоска здоровья и шприцы работают как обычно.",
             {L"Урон −8%", L"Урон −16%"}},
            {kRecovery, L"Быстрое восстановление",
             L"Начатое деление здоровья раньше начинает заполняться после ранения.",
             {L"Ждать 3 секунды вместо 5"}},
            {kSurgeon, L"Полевой хирург",
             L"Когда вы извлекаете пулю при тяжёлом ранении, здоровья остаётся больше.",
             {L"3 деления вместо 2", L"4 деления вместо 2"}},
            {kSecondWind, L"Второе дыхание",
             L"Смертельный удар не убивает вас, а оставляет одно деление здоровья.",
             {L"Не чаще раза в 10 минут"}},
            {kFireproof, L"Огнестойкость",
             L"Огонь ранит вас слабее.",
             {L"Урон от огня −20%", L"Урон от огня −40%", L"Урон от огня −60%"}},
            {kBlastproof, L"Взрывоустойчивость",
             L"Взрывы ранят вас слабее.",
             {L"Урон от взрывов −15%", L"Урон от взрывов −30%"}},
            {kImmunity, L"Иммунитет",
             L"Приступы малярии случаются реже.",
             {L"Приступы реже на 25%", L"Приступы реже на 50%"}},
            {kStamina, L"Выносливость",
             L"Бег, прыжки и плавание отнимают меньше сил.",
             {L"Расход сил −15%", L"Расход сил −30%", L"Расход сил −45%"}},
            {kRest, L"Быстрый отдых",
             L"Силы возвращаются быстрее.",
             {L"На 25% быстрее", L"На 50% быстрее"}},
            {kMovingTarget, L"Движущаяся мишень",
             L"В спринте и подкате вас труднее ранить.",
             {L"Урон на бегу −20%", L"Урон на бегу −35%"}},
            {kJump, L"Прыгучесть",
             L"Вы прыгаете выше.",
             {L"Прыжок выше на 20%", L"Прыжок выше на 40%"}},
            {kLanding, L"Мягкое приземление",
             L"Падения ранят вас слабее.",
             {L"Урон от падений −30%", L"Урон от падений −60%"}},
            {kSwimmer, L"Пловец",
             L"Вы быстрее плаваете и ныряете.",
             {L"Быстрее на 15%", L"Быстрее на 30%"}},
            {kAdrenaline, L"Адреналин",
             L"Каждое убийство возвращает часть сил, чтобы бежать дальше.",
             {L"Возвращает 15% сил", L"Возвращает 30% сил", L"Возвращает 45% сил"}},
            {kColdBlood, L"Хладнокровие",
             L"Убийство в голову сразу восполняет текущее неполное деление здоровья: только одно из пяти.",
             {L"Восполняет половину недостающего", L"Восполняет деление целиком"}},
            {kGunsmith, L"Оружейник",
             L"Ваше оружие медленнее изнашивается от стрельбы и дольше не клинит.",
             {L"Износ −20%", L"Износ −40%"}},
            {kFury, L"Кураж",
             L"2 секунды после убийства мачете вас труднее ранить.",
             {L"Урон −20%", L"Урон −40%"}},
            {kButcher, L"Мясник",
             L"Убийство мачете возвращает здоровье.",
             {L"Возвращает одно деление", L"Возвращает два деления"}},
            {kPathfinder, L"Следопыт",
             L"Больше опыта за разведку аванпостов, открытие убежищ и кейсы с алмазами.",
             {L"Опыт +25%", L"Опыт +50%"}},
            {kUnseen, L"Незаметность",
             L"Вне боя враги хуже видят вас издали и слышат ваши шаги с меньшего расстояния.",
             {L"Заметность −10%, шаги 5 м", L"Заметность −20%, шаги 3 м", L"Заметность −30%, шаги 1 м"}},
            {kShadow, L"Тень",
             L"В приседе вы быстрее и незаметнее. Шаги вдвое тише / бесшумны, а узнают вас на 1 / 2 с позже.",
             {L"Скорость +20%, заметность −15%", L"Скорость +40%, заметность −30%"}},
            {kSilentKill, L"Скрытное убийство",
             L"Скрытное убийство любым оружием не поднимает весь отряд: остальные вступят в бой, только когда заметят вас сами. Мачете из скрытности убивает сразу.",
             {L"Один удар, без общей тревоги"}},
            {kLuck, L"Удача",
             L"В кейсе с алмазами может найтись ещё 1 или 2 алмаза.",
             {L"Шанс 30%", L"Шанс 60%"}},
        },
    };

    std::atomic<Language> g_language{kEnglish};
}

void Speak(Language language) { g_language = language; }

Language Spoken() { return g_language; }

Language LanguageOf(std::string_view gameLanguage) {
    constexpr std::string_view kName = "russian";
    if (gameLanguage.size() != kName.size()) {
        return kEnglish;
    }
    for (size_t i = 0; i < kName.size(); ++i) {
        if ((gameLanguage[i] | 0x20) != kName[i]) {
            return kEnglish;
        }
    }
    return kRussian;
}

const wchar_t* Say(Phrase phrase) { return kPhrases[static_cast<size_t>(phrase)][Spoken()]; }

std::wstring Say(Phrase phrase, std::initializer_list<std::wstring> parts) {
    std::wstring text = Say(phrase);
    size_t from = 0;
    for (const std::wstring& part : parts) {
        const size_t at = text.find(L"{}", from);
        if (at == std::wstring::npos) {
            break;
        }
        text.replace(at, 2, part);
        from = at + part.size();
    }
    return text;
}

const SkillWords& WordsOf(int skill) { return kSkillWords[Spoken()][skill]; }

}
