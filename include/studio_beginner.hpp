#pragma once

#include <set>
#include <string>
#include <vector>

namespace naag {
namespace studio {

enum class LearnerPace {
    Young = 0,
    General = 1,
    Senior = 2
};

struct DiagnosticTranslation {
    std::string code;
    int line = 0;
    int col = 0;
    std::string hinglishMessage;
    std::string englishMessage;
    std::string suggestion;
    std::string technicalRaw;
};

struct LessonItem {
    int number = 0;
    std::string level;
    std::string title;
    std::string goal;
    std::string analogy;
    std::string youngNote;
    std::string seniorNote;
    std::string explanation;
    std::string code;
    std::string expectedOutput;
    std::string steps;
    std::string task;
    std::string taskExpected;
    std::string answer;
    std::string mistakes;
    std::string quizQuestion;
    std::vector<std::string> quizChoices;
    int quizCorrectIndex = 0;
    std::string quizHint;
    std::string quizWhyWrong;
};

struct ExerciseItem {
    int id = 0;
    int lessonNumber = 0;
    std::string type; // predict_output, fill_line, fix_mistake, complete_program, write_program, choose_expr
    std::string prompt;
    std::string starterCode;
    std::vector<std::string> choices;
    int correctChoice = -1;
    std::string expectedStdout;
    std::string hint;
    std::string wrongExplain;
    std::string solution;
};

struct ExerciseFeedback {
    bool passed = false;
    std::string message;
    std::string hint;
};

struct ProjectItem {
    std::string title;
    std::string level;
    std::string file;
    std::string goal;
    std::string requirements;
    std::string tasks;
    std::string expectedOutput;
};

struct GalleryItem {
    std::string filename;
    std::string title;
    std::string description;
    std::string concepts;
    std::string expectedOutput;
    std::string code;
};

struct StudioPrefs {
    bool beginnerMode = true;
    bool hinglishUi = true;
    int fontSizePt = 12;
    bool highContrast = false;
    bool reducedMotion = false;
    LearnerPace learnerPace = LearnerPace::General;
    std::string lastProjectDir;
};

struct LearningProgress {
    int currentLesson = 1;
    std::set<int> completedLessons;
    std::set<std::string> completedProjects;
    int exercisesPassed = 0;
    int totalAttempts = 0;
};

DiagnosticTranslation translateDiagnostic(const std::string& rawError);
std::string explainNaagLine(const std::string& line, bool hinglish = true);

std::vector<LessonItem> loadLessonsFromFile(const std::string& path);
std::vector<ExerciseItem> loadExercisesFromFile(const std::string& path);
std::vector<ProjectItem> loadProjectsFromFile(const std::string& path);
std::vector<GalleryItem> loadGalleryFromDir(const std::string& dir);

ExerciseFeedback evaluateChoiceExercise(const ExerciseItem& ex, int chosenIndex, bool hinglish = true);
ExerciseFeedback evaluateCodeExerciseOutput(const ExerciseItem& ex, const std::string& actualStdout, int exitCode, bool hinglish = true);

std::string getDefaultUserProgramsDir();
std::string getStudioPrefsPath();
StudioPrefs loadStudioPrefs(const std::string& path = "");
bool saveStudioPrefs(const StudioPrefs& prefs, const std::string& path = "");
StudioPrefs resetStudioPrefs(const std::string& path = "");

std::string getLearningProgressPath();
LearningProgress loadLearningProgress(const std::string& path = "");
bool saveLearningProgress(const LearningProgress& prog, const std::string& path = "");
LearningProgress resetLearningProgress(const std::string& path = "");
bool exportLearningProgress(const LearningProgress& prog, const std::string& outPath);

} // namespace studio
} // namespace naag
