#include "studio_beginner.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace fs = std::filesystem;

namespace naag {
namespace studio {

namespace {
std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}
} // namespace

DiagnosticTranslation translateDiagnostic(const std::string& rawError) {
    DiagnosticTranslation out;
    out.technicalRaw = trim(rawError);
    out.code = "ERR_GENERAL";

    std::smatch m;
    static const std::regex lineColRe(R"(Line\s+(\d+)(?:,\s*Col\s+(\d+))?)");
    if (std::regex_search(out.technicalRaw, m, lineColRe)) {
        out.line = std::stoi(m[1].str());
        if (m[2].matched) out.col = std::stoi(m[2].str());
    }

    // 1. Undefined variable
    static const std::regex undefRe(R"(Undefined variable '([^']+)')");
    if (std::regex_search(out.technicalRaw, m, undefRe) ||
        out.technicalRaw.find("maan_lo ka use karke") != std::string::npos) {
        out.code = "ERR_UNDEF_VAR";
        std::string varName = m.size() > 1 ? m[1].str() : "";
        out.hinglishMessage = varName.empty()
            ? "Ek variable aisa use hua hai jo pehle banaya nahi gaya. Kya aapne pehle maan_lo se ise banaya tha?"
            : ("'" + varName + "' naam ki koi value nahi mili. Kya aapne ise pehle maan_lo se banaya tha?");
        out.englishMessage = varName.empty()
            ? "A variable was used before being created."
            : ("'" + varName + "' has not been created yet. Declare it first with maan_lo.");
        out.suggestion = varName.empty() ? "maan_lo x = 10" : ("maan_lo " + varName + " = ...");
        return out;
    }

    // 2. Type mismatch
    if (out.technicalRaw.find("Type error") != std::string::npos ||
        out.technicalRaw.find("Type mismatch") != std::string::npos) {
        out.code = "ERR_TYPE_MISMATCH";
        out.hinglishMessage = "Yahan sahi type ki value nahi mili (jaise number ki jagah text ya ulta). Ek baar value check karo.";
        out.englishMessage = "The value type does not match what is expected here (for example text instead of number).";
        out.suggestion = "Check number vs text (\"...\") values.";
        return out;
    }

    // 3. Missing closing block ('khatam' / '}')
    if (out.technicalRaw.find("'khatam'") != std::string::npos ||
        out.technicalRaw.find("'}'") != std::string::npos ||
        out.technicalRaw.find("closing block") != std::string::npos) {
        out.code = "ERR_MISSING_BLOCK_END";
        out.hinglishMessage = "Aapne ek block shuru kiya hai, lekin use khatam karna bhool gaye. Kya aapne sahi jagah khatam likha hai?";
        out.englishMessage = "A block was opened without a matching closing 'khatam' or '}'.";
        out.suggestion = "Block ke end mein 'khatam' likho.";
        return out;
    }

    // 4. Division / modulo by zero
    if (out.technicalRaw.find("Zero (0) se divide") != std::string::npos ||
        out.technicalRaw.find("Division by zero") != std::string::npos) {
        out.code = "ERR_DIV_ZERO";
        out.hinglishMessage = "Kisi bhi number ko 0 se divide nahi kar sakte. 0 ke alawa koi aur number use karo.";
        out.englishMessage = "Cannot divide a number by zero.";
        out.suggestion = "Divide karne wala number 0 se alag rakho.";
        return out;
    }

    // 5. Missing parenthesis or string quote
    if (out.technicalRaw.find("')'") != std::string::npos ||
        out.technicalRaw.find("'('") != std::string::npos) {
        out.code = "ERR_MISSING_PAREN";
        out.hinglishMessage = "Bracket '(' ya ')' band karna reh gaya hai. Ek baar brackets gino.";
        out.englishMessage = "A parenthesis '(' or ')' is missing or unclosed.";
        out.suggestion = "Har '(' ke baad ')' lagao.";
        return out;
    }
    if (out.technicalRaw.find("String band nahi") != std::string::npos ||
        out.technicalRaw.find("unterminated") != std::string::npos) {
        out.code = "ERR_UNTERMINATED_STRING";
        out.hinglishMessage = "Aapne text likhne ke liye \" lagaya lekin end mein \" band karna bhool gaye.";
        out.englishMessage = "A text string is missing its closing '\"' quote.";
        out.suggestion = "Text ke end mein \" lagao.";
        return out;
    }

    // 6. Invalid module / import
    if (out.technicalRaw.find("Anjaan module") != std::string::npos ||
        out.technicalRaw.find("Unknown module") != std::string::npos) {
        out.code = "ERR_INVALID_IMPORT";
        out.hinglishMessage = "Yeh module ya package nahi mila. Naam aur spelling check karo.";
        out.englishMessage = "The imported module or package could not be found. Check its name and spelling.";
        out.suggestion = "Sahi module naam use karo (jaise: lao \"math_box\").";
        return out;
    }

    // 7. List / array index out of range
    if (out.technicalRaw.find("index out of range") != std::string::npos ||
        out.technicalRaw.find("List index") != std::string::npos) {
        out.code = "ERR_INDEX_OOB";
        out.hinglishMessage = "List mein jitne items hain, aap usse bahar ka number (index) maang rahe hain.";
        out.englishMessage = "The list index is outside the valid range (remember counting starts at 0).";
        out.suggestion = "Index 0 se (list ki lambai - 1) ke beech rakho.";
        return out;
    }

    // Fallback: preserve honest general message
    out.hinglishMessage = out.technicalRaw.empty()
        ? "Program mein ek galti mili. Code dobara check karo."
        : ("Is line mein ek galti mili: " + out.technicalRaw);
    out.englishMessage = out.technicalRaw.empty()
        ? "An error occurred while checking or running the program."
        : out.technicalRaw;
    return out;
}

std::string explainNaagLine(const std::string& rawLine, bool hinglish) {
    std::string line = trim(rawLine);
    if (line.empty()) {
        return hinglish ? "Yeh ek khali line hai." : "This is an empty line.";
    }
    if (line.rfind("//", 0) == 0) {
        return hinglish
            ? "Yeh ek comment (note) hai. Computer ise run nahi karta, sirf insaan ke padhne ke liye hota hai."
            : "This is a comment for humans; the computer skips it.";
    }
    if (line == "shuru" || line == "shuru {") {
        return hinglish ? "Yahan se aapka program shuru hota hai." : "Your program starts executing here.";
    }
    if (line == "khatam" || line == "}") {
        return hinglish ? "Yahan yeh block ya program khatam hota hai." : "This ends the current block or program.";
    }

    std::smatch m;
    static const std::regex maanLoRe(R"(^(?:maan_lo\s+)?([A-Za-z_][A-Za-z0-9_]*)(?:\s*:\s*[^=]+)?\s*=\s*(.+)$)");
    if (std::regex_match(line, m, maanLoRe)) {
        std::string v = m[1].str();
        std::string val = trim(m[2].str());
        if (val.rfind("pucho", 0) == 0 || val.rfind("puch", 0) == 0) {
            return hinglish
                ? ("Is line mein computer user se sawal poochhega aur jawab ko '" + v + "' mein save karega.")
                : ("This asks the user for input and stores the answer in '" + v + "'.");
        }
        return hinglish
            ? ("Is line mein hum '" + v + "' naam ki ek jagah bana rahe hain aur usmein " + val + " rakh rahe hain.")
            : ("This creates/updates '" + v + "' and stores " + val + " inside it.");
    }

    static const std::regex dikhaoRe(R"(^(?:dikhao|dikha)\s*(?:\((.+)\)|(.+))$)");
    if (std::regex_match(line, m, dikhaoRe)) {
        std::string expr = trim(m[1].matched ? m[1].str() : m[2].str());
        return hinglish
            ? ("Yeh line screen par " + expr + " dikhayegi.")
            : ("This prints " + expr + " on the screen.");
    }

    static const std::regex agarRe(R"(^agar\s+(.+?)\s*(?:toh|\{)?$)");
    if (std::regex_match(line, m, agarRe)) {
        std::string cond = trim(m[1].str());
        return hinglish
            ? ("Computer check karega ki '" + cond + "' sahi hai ya nahi; agar sahi hai toh neeche wala code chalega.")
            : ("The computer checks whether '" + cond + "' is true before running the block below.");
    }

    if (line.rfind("warna", 0) == 0) {
        return hinglish
            ? "Agar upar wali 'agar' shart galat nikle, toh yeh hissa chalega."
            : "Runs when the 'agar' condition above is false.";
    }
    if (line.rfind("jab_tak", 0) == 0) {
        return hinglish
            ? "Jab tak shart sahi rahegi, computer andar wala kaam baar-baar karega."
            : "Repeats the block inside while the condition stays true.";
    }
    if (line.rfind("har_ek", 0) == 0) {
        return hinglish
            ? "List ke har ek item ke liye andar wala code ek-ek baar chalega."
            : "Loops through each item in the list one by one.";
    }
    if (line.rfind("kaam ", 0) == 0) {
        return hinglish
            ? "Yahan ek naya kaam (function) banaya ja raha hai jise baad mein baar-baar bula sakte hain."
            : "Defines a reusable function ('kaam') that can be called later.";
    }
    if (line.rfind("wapas", 0) == 0) {
        return hinglish
            ? "Function apna kaam poora karke result wapas bhej raha hai."
            : "Returns the computed result back to the caller.";
    }
    if (line.rfind("koshish", 0) == 0 || line.rfind("try", 0) == 0) {
        return hinglish
            ? "Computer is code ko dhyan se chalayega; agar koi galti aayi toh 'pakdo' use sambhal lega."
            : "Runs code safely so any runtime error is caught by 'pakdo'.";
    }
    if (line.rfind("lao ", 0) == 0) {
        return hinglish
            ? "Yeh line ek extra toolbox (module/package) program mein jod rahi hai."
            : "Imports a standard library module or package.";
    }

    return hinglish
        ? "Yeh line ek custom ya complex instruction chala rahi hai (exact behavior run karke dekho)."
        : "This line runs a custom or multi-part expression; run the program or step debugger to inspect it.";
}

std::vector<LessonItem> loadLessonsFromFile(const std::string& path) {
    std::vector<LessonItem> items;
    std::ifstream in(path, std::ios::binary);
    if (!in) return items;

    LessonItem cur;
    std::string field;
    auto flushLesson = [&]() {
        if (cur.number > 0 && !cur.title.empty()) {
            cur.level = trim(cur.level);
            cur.goal = trim(cur.goal);
            cur.analogy = trim(cur.analogy);
            cur.youngNote = trim(cur.youngNote);
            cur.seniorNote = trim(cur.seniorNote);
            cur.code = trim(cur.code);
            cur.explanation = trim(cur.explanation);
            cur.expectedOutput = trim(cur.expectedOutput);
            cur.steps = trim(cur.steps);
            cur.task = trim(cur.task);
            cur.taskExpected = trim(cur.taskExpected);
            cur.answer = trim(cur.answer);
            cur.mistakes = trim(cur.mistakes);
            cur.quizQuestion = trim(cur.quizQuestion);
            cur.quizHint = trim(cur.quizHint);
            cur.quizWhyWrong = trim(cur.quizWhyWrong);
            items.push_back(cur);
        }
        cur = LessonItem{};
        field.clear();
    };

    auto splitPipe = [&](const std::string& s) {
        std::vector<std::string> parts;
        std::istringstream ss(s);
        std::string item;
        while (std::getline(ss, item, '|')) {
            std::string t = trim(item);
            if (!t.empty()) parts.push_back(t);
        }
        return parts;
    };

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "---LESSON---") {
            flushLesson();
            continue;
        }
        auto starts = [&](const char* key) { return line.rfind(key, 0) == 0; };
        if (starts("NUMBER:")) {
            try { cur.number = std::stoi(trim(line.substr(7))); } catch (...) { cur.number = 0; }
            field.clear();
        }
        else if (starts("LEVEL:")) { cur.level = trim(line.substr(6)); field.clear(); }
        else if (starts("TITLE:")) { cur.title = trim(line.substr(6)); field.clear(); }
        else if (starts("GOAL:")) { field = "GOAL"; cur.goal = trim(line.substr(5)); }
        else if (starts("ANALOGY:")) { field = "ANA"; cur.analogy = trim(line.substr(8)); }
        else if (starts("YOUNG_NOTE:")) { field = "YNG"; cur.youngNote = trim(line.substr(11)); }
        else if (starts("SENIOR_NOTE:")) { field = "SNR"; cur.seniorNote = trim(line.substr(12)); }
        else if (starts("EXPLANATION:")) { field = "EXP"; cur.explanation = trim(line.substr(12)); }
        else if (starts("CODE:")) { field = "CODE"; }
        else if (starts("EXPECTED:")) { field = "OUT"; cur.expectedOutput = trim(line.substr(9)); }
        else if (starts("STEPS:")) { field = "STEPS"; cur.steps = trim(line.substr(6)); }
        else if (starts("TASK:")) { field = "TASK"; cur.task = trim(line.substr(5)); }
        else if (starts("TASK_EXPECTED:")) { field = "TOUT"; cur.taskExpected = trim(line.substr(14)); }
        else if (starts("ANSWER:")) { field = "ANS"; }
        else if (starts("MISTAKES:")) { field = "MIST"; cur.mistakes = trim(line.substr(9)); }
        else if (starts("QUIZ_Q:")) { cur.quizQuestion = trim(line.substr(7)); field.clear(); }
        else if (starts("QUIZ_CHOICES:")) { cur.quizChoices = splitPipe(line.substr(13)); field.clear(); }
        else if (starts("QUIZ_ANS:")) {
            try { cur.quizCorrectIndex = std::stoi(trim(line.substr(9))); } catch (...) { cur.quizCorrectIndex = 0; }
            field.clear();
        }
        else if (starts("QUIZ_HINT:")) { cur.quizHint = trim(line.substr(10)); field.clear(); }
        else if (starts("QUIZ_WHY:")) { cur.quizWhyWrong = trim(line.substr(9)); field.clear(); }
        else {
            if (field == "GOAL") cur.goal += (cur.goal.empty() ? "" : "\n") + line;
            else if (field == "ANA") cur.analogy += (cur.analogy.empty() ? "" : "\n") + line;
            else if (field == "YNG") cur.youngNote += (cur.youngNote.empty() ? "" : "\n") + line;
            else if (field == "SNR") cur.seniorNote += (cur.seniorNote.empty() ? "" : "\n") + line;
            else if (field == "EXP") cur.explanation += (cur.explanation.empty() ? "" : "\n") + line;
            else if (field == "CODE") cur.code += line + "\n";
            else if (field == "OUT") cur.expectedOutput += (cur.expectedOutput.empty() ? "" : "\n") + line;
            else if (field == "STEPS") cur.steps += (cur.steps.empty() ? "" : "\n") + line;
            else if (field == "TASK") cur.task += (cur.task.empty() ? "" : "\n") + line;
            else if (field == "TOUT") cur.taskExpected += (cur.taskExpected.empty() ? "" : "\n") + line;
            else if (field == "ANS") cur.answer += line + "\n";
            else if (field == "MIST") cur.mistakes += (cur.mistakes.empty() ? "" : "\n") + line;
        }
    }
    flushLesson();
    return items;
}

std::vector<ExerciseItem> loadExercisesFromFile(const std::string& path) {
    std::vector<ExerciseItem> items;
    std::ifstream in(path, std::ios::binary);
    if (!in) return items;

    ExerciseItem cur;
    std::string field;
    auto flushEx = [&]() {
        if (cur.id > 0 && !cur.prompt.empty()) {
            cur.prompt = trim(cur.prompt);
            cur.starterCode = trim(cur.starterCode);
            cur.expectedStdout = trim(cur.expectedStdout);
            cur.hint = trim(cur.hint);
            cur.wrongExplain = trim(cur.wrongExplain);
            cur.solution = trim(cur.solution);
            items.push_back(cur);
        }
        cur = ExerciseItem{};
        field.clear();
    };

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "---EXERCISE---") {
            flushEx();
            continue;
        }
        auto starts = [&](const char* key) { return line.rfind(key, 0) == 0; };
        if (starts("ID:")) {
            try { cur.id = std::stoi(trim(line.substr(3))); } catch (...) { cur.id = 0; }
            field.clear();
        } else if (starts("LESSON:")) {
            try { cur.lessonNumber = std::stoi(trim(line.substr(7))); } catch (...) { cur.lessonNumber = 0; }
            field.clear();
        } else if (starts("TYPE:")) { cur.type = trim(line.substr(5)); field.clear(); }
        else if (starts("PROMPT:")) { field = "PRM"; cur.prompt = trim(line.substr(7)); }
        else if (starts("STARTER:")) { field = "STR"; }
        else if (starts("CHOICES:")) {
            std::istringstream ss(line.substr(8));
            std::string c;
            while (std::getline(ss, c, '|')) {
                std::string t = trim(c);
                if (!t.empty()) cur.choices.push_back(t);
            }
            field.clear();
        } else if (starts("CORRECT_CHOICE:")) {
            try { cur.correctChoice = std::stoi(trim(line.substr(15))); } catch (...) { cur.correctChoice = -1; }
            field.clear();
        } else if (starts("EXPECTED_STDOUT:")) { field = "EXP"; cur.expectedStdout = trim(line.substr(16)); }
        else if (starts("HINT:")) { field = "HNT"; cur.hint = trim(line.substr(5)); }
        else if (starts("WRONG_EXPLAIN:")) { field = "WRG"; cur.wrongExplain = trim(line.substr(14)); }
        else if (starts("SOLUTION:")) { field = "SOL"; cur.solution = trim(line.substr(9)); }
        else {
            if (field == "PRM") cur.prompt += (cur.prompt.empty() ? "" : "\n") + line;
            else if (field == "STR") cur.starterCode += line + "\n";
            else if (field == "EXP") cur.expectedStdout += (cur.expectedStdout.empty() ? "" : "\n") + line;
            else if (field == "HNT") cur.hint += (cur.hint.empty() ? "" : "\n") + line;
            else if (field == "WRG") cur.wrongExplain += (cur.wrongExplain.empty() ? "" : "\n") + line;
            else if (field == "SOL") cur.solution += (cur.solution.empty() ? "" : "\n") + line;
        }
    }
    flushEx();
    return items;
}

std::vector<ProjectItem> loadProjectsFromFile(const std::string& path) {
    std::vector<ProjectItem> items;
    std::ifstream in(path, std::ios::binary);
    if (!in) return items;

    ProjectItem cur;
    auto flushProj = [&]() {
        if (!cur.title.empty() && !cur.file.empty()) {
            items.push_back(cur);
        }
        cur = ProjectItem{};
    };

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "---PROJECT---") {
            flushProj();
            continue;
        }
        auto starts = [&](const char* key) { return line.rfind(key, 0) == 0; };
        if (starts("TITLE:")) cur.title = trim(line.substr(6));
        else if (starts("LEVEL:")) cur.level = trim(line.substr(6));
        else if (starts("FILE:")) cur.file = trim(line.substr(5));
        else if (starts("GOAL:")) cur.goal = trim(line.substr(5));
        else if (starts("REQUIREMENTS:")) cur.requirements = trim(line.substr(13));
        else if (starts("TASKS:")) cur.tasks = trim(line.substr(6));
        else if (starts("EXPECTED:")) cur.expectedOutput = trim(line.substr(9));
    }
    flushProj();
    return items;
}

ExerciseFeedback evaluateChoiceExercise(const ExerciseItem& ex, int chosenIndex, bool hinglish) {
    ExerciseFeedback fb;
    if (ex.correctChoice < 0 || chosenIndex < 0 || chosenIndex >= static_cast<int>(ex.choices.size())) {
        fb.passed = false;
        fb.message = hinglish ? "Kripya sahi option number chunein." : "Please select a valid choice.";
        fb.hint = ex.hint;
        return fb;
    }
    if (chosenIndex == ex.correctChoice) {
        fb.passed = true;
        fb.message = hinglish
            ? "Shabash! Bilkul sahi jawab! Ab agle kadam par chalo."
            : "Great job! That is the right answer.";
        return fb;
    }
    fb.passed = false;
    fb.message = ex.wrongExplain.empty()
        ? (hinglish ? "Yeh jawab sahi nahi hai. Dobara koshish karo!" : "That answer is not quite right. Try again!")
        : ex.wrongExplain;
    fb.hint = ex.hint;
    return fb;
}

ExerciseFeedback evaluateCodeExerciseOutput(const ExerciseItem& ex, const std::string& actualStdout, int exitCode, bool hinglish) {
    auto normOut = [](const std::string& s) {
        std::istringstream ss(s);
        std::string line;
        std::ostringstream out;
        bool first = true;
        while (std::getline(ss, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            std::string t = trim(line);
            if (t.empty()) continue;
            if (!first) out << "\n";
            first = false;
            out << t;
        }
        return out.str();
    };

    ExerciseFeedback fb;
    if (exitCode != 0) {
        fb.passed = false;
        fb.message = hinglish
            ? "Program mein galti aayi hai. Neeche output/error padhkar sudharo aur dobara chalao!"
            : "The program had an error. Read the diagnostic below and try again.";
        fb.hint = ex.hint;
        return fb;
    }
    std::string got = normOut(actualStdout);
    std::string exp = normOut(ex.expectedStdout);
    if (!exp.empty() && got == exp) {
        fb.passed = true;
        fb.message = hinglish
            ? "Shabash! Aapka program bilkul sahi chala aur sahi output diya!"
            : "Awesome! Your program ran and produced the expected output.";
        return fb;
    }
    fb.passed = false;
    fb.message = hinglish
        ? ("Output match nahi hua. Aapka output: '" + got + "' | Chahiye tha: '" + exp + "'")
        : ("Output mismatch. Got: '" + got + "' | Expected: '" + exp + "'");
    fb.hint = ex.hint;
    return fb;
}

std::vector<GalleryItem> loadGalleryFromDir(const std::string& dir) {
    std::vector<GalleryItem> items;
    std::error_code ec;
    if (!fs::exists(dir, ec)) return items;
    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".ng") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const auto& fp : files) {
        std::ifstream in(fp, std::ios::binary);
        if (!in) continue;
        GalleryItem g;
        g.filename = fp.filename().string();
        g.title = g.filename;
        std::string line;
        std::ostringstream codeSs;
        while (std::getline(in, line)) {
            if (!line.empty() && line.back() == '\r') line.pop_back();
            codeSs << line << "\n";
            if (line.rfind("// Title:", 0) == 0) g.title = trim(line.substr(9));
            else if (line.rfind("// What:", 0) == 0) g.description = trim(line.substr(8));
            else if (line.rfind("// Concepts:", 0) == 0) g.concepts = trim(line.substr(12));
            else if (line.rfind("// Expected:", 0) == 0) g.expectedOutput = trim(line.substr(12));
        }
        g.code = codeSs.str();
        items.push_back(std::move(g));
    }
    return items;
}

std::string getDefaultUserProgramsDir() {
    const char* profile = std::getenv("USERPROFILE");
    if (!profile) profile = std::getenv("HOME");
    fs::path base = profile ? fs::path(profile) / "Documents" / "NaagPrograms" : fs::current_path() / "NaagPrograms";
    std::error_code ec;
    fs::create_directories(base, ec);
    return base.string();
}

std::string getStudioPrefsPath() {
    const char* appdata = std::getenv("APPDATA");
    if (!appdata) appdata = std::getenv("HOME");
    fs::path dir = appdata ? fs::path(appdata) / "NaagStudio" : fs::temp_directory_path() / "NaagStudio";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return (dir / "prefs.ini").string();
}

StudioPrefs loadStudioPrefs(const std::string& customPath) {
    StudioPrefs p;
    p.lastProjectDir = getDefaultUserProgramsDir();
    std::string path = customPath.empty() ? getStudioPrefsPath() : customPath;
    std::ifstream in(path);
    if (!in) return p;

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        if (k == "beginner_mode") p.beginnerMode = (v != "0" && v != "false");
        else if (k == "hinglish_ui") p.hinglishUi = (v != "0" && v != "false");
        else if (k == "font_size_pt") {
            try {
                int sz = std::stoi(v);
                if (sz >= 9 && sz <= 24) p.fontSizePt = sz;
            } catch (...) {}
        } else if (k == "high_contrast") p.highContrast = (v == "1" || v == "true");
        else if (k == "reduced_motion") p.reducedMotion = (v == "1" || v == "true");
        else if (k == "learner_pace") {
            try {
                int lp = std::stoi(v);
                if (lp >= 0 && lp <= 2) p.learnerPace = static_cast<LearnerPace>(lp);
            } catch (...) {}
        }
        else if (k == "last_project_dir" && !v.empty()) p.lastProjectDir = v;
    }
    return p;
}

bool saveStudioPrefs(const StudioPrefs& prefs, const std::string& customPath) {
    std::string path = customPath.empty() ? getStudioPrefsPath() : customPath;
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << "beginner_mode=" << (prefs.beginnerMode ? 1 : 0) << "\n";
    out << "hinglish_ui=" << (prefs.hinglishUi ? 1 : 0) << "\n";
    out << "font_size_pt=" << std::clamp(prefs.fontSizePt, 9, 24) << "\n";
    out << "high_contrast=" << (prefs.highContrast ? 1 : 0) << "\n";
    out << "reduced_motion=" << (prefs.reducedMotion ? 1 : 0) << "\n";
    out << "learner_pace=" << static_cast<int>(prefs.learnerPace) << "\n";
    out << "last_project_dir=" << prefs.lastProjectDir << "\n";
    return out.good();
}

StudioPrefs resetStudioPrefs(const std::string& customPath) {
    StudioPrefs def;
    def.lastProjectDir = getDefaultUserProgramsDir();
    saveStudioPrefs(def, customPath);
    return def;
}

std::string getLearningProgressPath() {
    const char* appdata = std::getenv("APPDATA");
    if (!appdata) appdata = std::getenv("HOME");
    fs::path dir = appdata ? fs::path(appdata) / "NaagStudio" : fs::temp_directory_path() / "NaagStudio";
    std::error_code ec;
    fs::create_directories(dir, ec);
    return (dir / "learning_progress.ini").string();
}

LearningProgress loadLearningProgress(const std::string& customPath) {
    LearningProgress prog;
    std::string path = customPath.empty() ? getLearningProgressPath() : customPath;
    std::ifstream in(path);
    if (!in) return prog;

    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = trim(line.substr(0, eq));
        std::string v = trim(line.substr(eq + 1));
        if (k == "current_lesson") {
            try {
                int cl = std::stoi(v);
                if (cl >= 1 && cl <= 100) prog.currentLesson = cl;
            } catch (...) {}
        } else if (k == "exercises_passed") {
            try {
                int ep = std::stoi(v);
                if (ep >= 0) prog.exercisesPassed = ep;
            } catch (...) {}
        } else if (k == "total_attempts") {
            try {
                int ta = std::stoi(v);
                if (ta >= 0) prog.totalAttempts = ta;
            } catch (...) {}
        } else if (k == "completed_lessons") {
            std::istringstream ss(v);
            std::string tok;
            while (std::getline(ss, tok, ',')) {
                try {
                    int n = std::stoi(trim(tok));
                    if (n >= 1) prog.completedLessons.insert(n);
                } catch (...) {}
            }
        } else if (k == "completed_projects") {
            std::istringstream ss(v);
            std::string tok;
            while (std::getline(ss, tok, ',')) {
                std::string t = trim(tok);
                if (!t.empty()) prog.completedProjects.insert(t);
            }
        }
    }
    return prog;
}

bool saveLearningProgress(const LearningProgress& prog, const std::string& customPath) {
    std::string path = customPath.empty() ? getLearningProgressPath() : customPath;
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    std::ofstream out(path, std::ios::trunc);
    if (!out) return false;
    out << "current_lesson=" << std::max(1, prog.currentLesson) << "\n";
    out << "exercises_passed=" << std::max(0, prog.exercisesPassed) << "\n";
    out << "total_attempts=" << std::max(0, prog.totalAttempts) << "\n";
    out << "completed_lessons=";
    bool first = true;
    for (int n : prog.completedLessons) {
        if (!first) out << ",";
        first = false;
        out << n;
    }
    out << "\ncompleted_projects=";
    first = true;
    for (const auto& p : prog.completedProjects) {
        if (!first) out << ",";
        first = false;
        out << p;
    }
    out << "\n";
    return out.good();
}

LearningProgress resetLearningProgress(const std::string& customPath) {
    LearningProgress def;
    saveLearningProgress(def, customPath);
    return def;
}

bool exportLearningProgress(const LearningProgress& prog, const std::string& outPath) {
    std::ofstream out(outPath, std::ios::trunc);
    if (!out) return false;
    out << "N.A.A.G. Learning Progress Export (Offline, No Personal Data)\n";
    out << "Current Lesson: " << prog.currentLesson << "\n";
    out << "Completed Lessons Count: " << prog.completedLessons.size() << "\n";
    out << "Exercises Passed: " << prog.exercisesPassed << " / Attempts: " << prog.totalAttempts << "\n";
    out << "Completed Projects Count: " << prog.completedProjects.size() << "\n";
    return out.good();
}

} // namespace studio
} // namespace naag
