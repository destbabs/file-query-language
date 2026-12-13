#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

namespace fs = std::filesystem;

const fs::path script = "synax.txt"; // add a custom extension

enum class TokenType { KEYWORD, STRING, UNKNOWN, END_OF_FILE };

struct Token {
    TokenType type;
    std::string value;
};

struct Job {
    std::string targetFolder;
    std::string extension;
    std::string moveTo;
    std::string copyTo;
    std::string deleteFrom;
};

[[noreturn]] void fail(const std::string& message) {
    std::cerr << message << '\n';
    std::exit(1);
}

std::vector<Token> Lexer(const fs::path& path) {
    std::ifstream file(path);
    if (!file) fail("Error: can't open " + path.string());

    const std::string keywords[] = {"target", "grab", "move", "delete", "Copy"};
    std::vector<Token> tokens;
    std::string word;

    while (file >> word) {
        bool isKeyword = false;
        for (const auto& kw : keywords) {
            if (word == kw) isKeyword = true;
        }

        if (isKeyword) {
            tokens.push_back({TokenType::KEYWORD, word});
        } else if (word.front() == '"') {
            std::string text = word.substr(1);
            char c;
            // Read up to the closing quote, keeping spaces exactly as written
            if (text.empty() || text.back() != '"') {
                while (file.get(c) && c != '"' && c != '\n') text += c;
                if (!file || c != '"') fail("Syntax Error: unterminated quoted string");
            } else {
                text.pop_back();
            }
            tokens.push_back({TokenType::STRING, text});
        } else {
            tokens.push_back({TokenType::UNKNOWN, word});
        }
    }
    tokens.push_back({TokenType::END_OF_FILE, ""});
    return tokens;
}

Job Parser(const std::vector<Token>& tokens) {
    Job job;
    std::size_t current = 0;

    while (tokens[current].type != TokenType::END_OF_FILE) {
        const Token& command = tokens[current++];
        if (command.type != TokenType::KEYWORD)
            fail("Syntax Error: expected a command, got " + command.value);

        const Token& argument = tokens[current];
        if (argument.type != TokenType::STRING || argument.value.empty())
            fail("Syntax Error: expected a quoted value after '" + command.value + "'");
        current++;

        if (command.value == "target") job.targetFolder = argument.value;
        else if (command.value == "grab") job.extension = argument.value;
        else if (command.value == "move") job.moveTo = argument.value;
        else if (command.value == "Copy") job.copyTo = argument.value;
        else job.deleteFrom = argument.value;
    }

    if (job.targetFolder.empty() || job.extension.empty())
        fail("Script Error: 'target' and 'grab' are required");
    if (job.moveTo.empty() && job.copyTo.empty() && job.deleteFrom.empty())
        fail("Script Error: need 'move', 'Copy' or 'delete'");
    if (job.extension.front() != '.')
        fail("Script Error: extension must start with a dot, like \".txt\"");

    return job;
}

void prepareFolder(const fs::path& source, const fs::path& folder) {
    std::error_code ec;
    fs::create_directories(folder, ec);
    if (ec || !fs::is_directory(folder)) fail("Invalid folder: " + folder.string());
    if (fs::equivalent(source, folder, ec))
        fail("Destination is the same as the target folder");
}

// Searches subfolders too. Folders listed in 'skip' are not entered
std::vector<fs::path> findMatches(const fs::path& folder, const std::string& extension,
                                  const std::vector<std::string>& skip = {}) {
    std::vector<fs::path> matches;
    for (auto it = fs::recursive_directory_iterator(folder);
         it != fs::recursive_directory_iterator(); ++it) {
        if (it->is_directory()) {
            for (const auto& other : skip) {
                std::error_code ec;
                if (!other.empty() && fs::equivalent(it->path(), other, ec))
                    it.disable_recursion_pending();
            }
        } else if (it->is_regular_file() && it->path().extension() == extension) {
            matches.push_back(it->path());
        }
    }
    return matches;
}

// Runs last. Removes only matching files, never folders
int deleteStep(const Job& job) {
    const fs::path folder = job.deleteFrom;
    if (!fs::is_directory(folder)) fail("Invalid delete folder: " + folder.string());
    std::error_code ec;
    if (!job.copyTo.empty() && fs::equivalent(folder, job.copyTo, ec))
        fail("Not deleting: that would remove the copies just made");

    const auto matches = findMatches(folder, job.extension);
    if (matches.empty()) return 0;

    for (const auto& file : matches) std::cout << "  " << file.string() << '\n';
    std::cout << "Permanently delete these " << matches.size() << " file(s)? (y/n): ";
    std::string answer;
    std::cin >> answer;
    if (answer != "y") {
        std::cout << "Nothing deleted\n";
        return 0;
    }

    int result = 0;
    for (const auto& file : matches) {
        fs::remove(file, ec);
        if (ec) {
            std::cerr << "Could not delete " << file << ": " << ec.message() << '\n';
            result = 1;
        }
    }
    return result;
}

int executeJob(const Job& job) {
    const fs::path source = job.targetFolder;
    if (!fs::is_directory(source)) fail("Invalid target folder");

    if (!job.copyTo.empty()) prepareFolder(source, job.copyTo);
    if (!job.moveTo.empty()) prepareFolder(source, job.moveTo);

    const auto matches = findMatches(source, job.extension, {job.copyTo, job.moveTo});

    int result = 0;
    for (const auto& file : matches) {
        std::error_code ec;
        // Path inside the target folder, e.g. "week1/notes.pdf"
        const fs::path relative = file.lexically_relative(source);

        // Order: copy first, then move
        if (!job.copyTo.empty()) {
            // Never overwrites: an existing file is reported as an error
            const fs::path newCopy = fs::path(job.copyTo) / relative;
            fs::create_directories(newCopy.parent_path(), ec);
            if (!ec) fs::copy_file(file, newCopy, ec);
            if (ec) {
                std::cerr << "Could not copy " << file << ": " << ec.message() << '\n';
                result = 1;
                continue; // keep the original if the copy failed
            }
        }

        if (!job.moveTo.empty()) {
            const fs::path newPath = fs::path(job.moveTo) / relative;
            if (fs::exists(newPath)) {
                std::cerr << "Skipped, already exists: " << newPath << '\n';
                result = 1;
                continue;
            }
            fs::create_directories(newPath.parent_path(), ec);
            if (!ec) fs::rename(file, newPath, ec);
        }

        if (ec) {
            std::cerr << "Failed on " << file << ": " << ec.message() << '\n';
            result = 1;
        }
    }

    if (!job.deleteFrom.empty()) {
        if (result != 0) std::cerr << "Delete skipped because of the errors above\n";
        else result = deleteStep(job);
    }
    return result;
}

int main() {
    try {
        const Job job = Parser(Lexer(script));
        const int result = executeJob(job);
        if (result == 0) std::cout << "Done\n";
        return result;
    } catch (const fs::filesystem_error& error) {
        std::cerr << "File error: " << error.what() << '\n';
        return 1;
    }
}