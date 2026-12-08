#include "studio_beginner.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

int main() {
    using namespace naag::studio;

    // 1. Diagnostic translations
    auto d1 = translateDiagnostic("Runtime Error (Line 3): 'umr' naam ki koi value nahi mili. (Technical: Undefined variable 'umr')");
    assert(d1.code == "ERR_UNDEF_VAR");
    assert(d1.line == 3);
    assert(d1.hinglishMessage.find("maan_lo") != std::string::npos);

    auto d2 = translateDiagnostic("Line 2, Col 5: Type error: cannot assign 'text' to 'x: number'.");
    assert(d2.code == "ERR_TYPE_MISMATCH");
    assert(d2.line == 2 && d2.col == 5);

    auto d3 = translateDiagnostic("Line 4: Block band karne ke liye 'khatam' likhna zaroori hai.");
    assert(d3.code == "ERR_MISSING_BLOCK_END");

    auto d4 = translateDiagnostic("Runtime Error (Line 1): Zero (0) se divide nahi kar sakte!");
    assert(d4.code == "ERR_DIV_ZERO");

    auto d5 = translateDiagnostic("Line 2: Anjaan module ya package 'foo'!");
    assert(d5.code == "ERR_INVALID_IMPORT");
    assert(!d5.englishMessage.empty() && d5.englishMessage.find("Anjaan") == std::string::npos);

    auto d6 = translateDiagnostic("Runtime Error (Line 3): List index out of range hai (index: 9, size: 2).");
    assert(d6.code == "ERR_INDEX_OOB");
    assert(!d6.englishMessage.empty() && d6.englishMessage.find("outside the valid range") != std::string::npos);

    // 2. Offline code explainer
    assert(explainNaagLine("maan_lo naam = \"Anuj\"", true).find("naam") != std::string::npos);
    assert(explainNaagLine("agar age >= 18 toh", true).find("check karega") != std::string::npos);
    assert(explainNaagLine("dikhao \"Namaste\"", true).find("Namaste") != std::string::npos);
    assert(explainNaagLine("foo(bar(baz(1 + 2)))", true).find("complex") != std::string::npos);

    // 3. Learning Center lessons (30 lessons across 3 levels)
    auto lessons = loadLessonsFromFile("resources/lessons.txt");
    assert(lessons.size() >= 30);
    assert(lessons[0].number == 1 && !lessons[0].code.empty() && !lessons[0].task.empty());
    assert(!lessons[0].goal.empty() && !lessons[0].analogy.empty() && !lessons[0].mistakes.empty());
    assert(!lessons[0].quizQuestion.empty() && lessons[0].quizChoices.size() == 4);
    assert(lessons[9].number == 10);
    assert(lessons[29].number == 30);

    // 3b. Interactive exercises & evaluation
    auto exercises = loadExercisesFromFile("resources/exercises.txt");
    assert(exercises.size() >= 8);
    auto fbRight = evaluateChoiceExercise(exercises[0], exercises[0].correctChoice, true);
    assert(fbRight.passed);
    auto fbWrong = evaluateChoiceExercise(exercises[0], (exercises[0].correctChoice + 1) % 4, true);
    assert(!fbWrong.passed && !fbWrong.hint.empty() && !fbWrong.message.empty());
    auto fbCodeOk = evaluateCodeExerciseOutput(exercises[3], "Namaste Naag\r\n", 0, true);
    assert(fbCodeOk.passed);
    auto fbCodeBad = evaluateCodeExerciseOutput(exercises[3], "Wrong\n", 0, true);
    assert(!fbCodeBad.passed && !fbCodeBad.hint.empty());

    // 3c. Project packs
    auto projects = loadProjectsFromFile("resources/projects.txt");
    assert(projects.size() >= 10);

    // 3d. Learning progress persistence & malformed recovery
    auto tmpProg = (std::filesystem::temp_directory_path() / "naag_studio_test_progress.ini").string();
    std::filesystem::remove(tmpProg);
    LearningProgress lpMissing = loadLearningProgress(tmpProg);
    assert(lpMissing.currentLesson == 1 && lpMissing.completedLessons.empty());

    LearningProgress lp;
    lp.currentLesson = 7;
    lp.completedLessons.insert(1);
    lp.completedLessons.insert(2);
    lp.completedProjects.insert("Shop Billing System");
    lp.exercisesPassed = 3;
    lp.totalAttempts = 5;
    assert(saveLearningProgress(lp, tmpProg));

    LearningProgress lpLoaded = loadLearningProgress(tmpProg);
    assert(lpLoaded.currentLesson == 7);
    assert(lpLoaded.completedLessons.size() == 2);
    assert(lpLoaded.completedProjects.count("Shop Billing System") == 1);
    assert(lpLoaded.exercisesPassed == 3 && lpLoaded.totalAttempts == 5);

    auto tmpExp = (std::filesystem::temp_directory_path() / "naag_studio_test_export.txt").string();
    assert(exportLearningProgress(lpLoaded, tmpExp));
    std::filesystem::remove(tmpExp);

    {
        std::ofstream badProg(tmpProg, std::ios::trunc);
        badProg << "garbage_line\ncurrent_lesson=9999\nexercises_passed=abc\ncompleted_lessons=1,bad,3\n";
    }
    LearningProgress lpRec = loadLearningProgress(tmpProg);
    assert(lpRec.currentLesson == 1);
    assert(lpRec.exercisesPassed == 0);
    assert(lpRec.completedLessons.count(1) == 1 && lpRec.completedLessons.count(3) == 1);

    LearningProgress lpReset = resetLearningProgress(tmpProg);
    assert(lpReset.currentLesson == 1 && lpReset.completedLessons.empty());
    std::filesystem::remove(tmpProg);

    // 4. Beginner Example Gallery (11 examples)
    auto gallery = loadGalleryFromDir("examples/beginner_gallery");
    assert(gallery.size() == 11);

    // 5. Preferences persistence & validation
    auto tmpPrefs = (std::filesystem::temp_directory_path() / "naag_studio_test_prefs.ini").string();
    std::filesystem::remove(tmpPrefs);
    StudioPrefs p;
    p.beginnerMode = false;
    p.hinglishUi = false;
    p.fontSizePt = 18;
    p.highContrast = true;
    p.reducedMotion = true;
    p.lastProjectDir = "C:/Temp/NaagTest";
    assert(saveStudioPrefs(p, tmpPrefs));

    StudioPrefs loaded = loadStudioPrefs(tmpPrefs);
    assert(loaded.beginnerMode == false);
    assert(loaded.hinglishUi == false);
    assert(loaded.fontSizePt == 18);
    assert(loaded.highContrast == true);
    assert(loaded.reducedMotion == true);

    StudioPrefs def = resetStudioPrefs(tmpPrefs);
    assert(def.beginnerMode == true && def.hinglishUi == true && def.fontSizePt == 12 && def.highContrast == false && def.reducedMotion == false);

    // 6. Recovery from missing, malformed, and out-of-range preferences files
    std::filesystem::remove(tmpPrefs);
    StudioPrefs missing = loadStudioPrefs(tmpPrefs);
    assert(missing.beginnerMode == true && missing.fontSizePt == 12 && missing.highContrast == false);

    {
        std::ofstream bad(tmpPrefs, std::ios::trunc);
        bad << "not_an_ini_line\nfont_size_pt=999\nhigh_contrast=maybe\nreduced_motion=invalid\nbeginner_mode=junk\n";
    }
    StudioPrefs recovered = loadStudioPrefs(tmpPrefs);
    assert(recovered.fontSizePt == 12);
    assert(recovered.highContrast == false);
    assert(recovered.reducedMotion == false);
    assert(recovered.beginnerMode == true);

    {
        std::ofstream bad2(tmpPrefs, std::ios::trunc);
        bad2 << "font_size_pt=notanumber\n";
    }
    StudioPrefs recovered2 = loadStudioPrefs(tmpPrefs);
    assert(recovered2.fontSizePt == 12);
    std::filesystem::remove(tmpPrefs);

    std::cout << "STUDIO_UNIT_TESTS_OK\n";
    return 0;
}
