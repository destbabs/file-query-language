# include<iostream>
# include <filesystem>
# include <string>
# include <fstream>
# include <sstream>
# include <vector>

namespace fs = std::filesystem;



fs::path script = "syntax.txt"; // add a custom extension 


enum class TokenType {KEYWORD, STRING,UNKNOWN, END_OF_FILE};

struct Token{ 
    TokenType type;
    std::string value;
};

std::string tokenTypetoString(TokenType type){ // convert token type to string
    switch (type)
    {
    case TokenType::KEYWORD: return "KEYWORD";
    case TokenType::STRING:      return "STRING";
    case TokenType::UNKNOWN:     return "UNKNOWN";
    case TokenType::END_OF_FILE: return "END_OF_FILE";
    default:                     return "INVALID";
    }
}

std::ifstream open_file(fs::path script){
    std:: ifstream file(script);
    if (!file.is_open()){
        std::cerr <<"error : cant open";
        return {};
    }
    return file;
}


std::vector<Token> Lexer(fs::path script){ // tokenizes

    std::vector<Token> tokens;

    std::string KEYWORDS[3] = {"target", "grab", "move"}; // available keyword 
    
    std::ifstream file = open_file(script);

    std::string word;

    while (file >> word) { // read a word at a time from file
        bool isKeyword = false;

        for (std::string kw : KEYWORDS) { // check for keyword
            if (word == kw) {
                isKeyword = true;
                break;
            }
        }
        if (isKeyword) {
            tokens.push_back({TokenType::KEYWORD, word}); // ading to the vector
        }
        else if (word.size() >= 2 && word.front() == '"' && word.back() == '"') {
            std::string cleanStr = word.substr(1, word.size() - 2); // extract the main string 
            tokens.push_back({TokenType::STRING, cleanStr});
        }
        else if (word.front() == '"') {
            // Handle multi-word quoted string- check for begining '"' and ending '"'
            std::string quoted = word.substr(1);
            bool closed = false;
            while (file >> word) {
                if (!word.empty() && word.back() == '"') {
                    quoted += " " + word.substr(0, word.size() - 1);
                    closed = true;
                    break;
                }
                quoted += " " + word;
            }
            if (closed) {
                tokens.push_back({TokenType::STRING, quoted});
            } else {
                tokens.push_back({TokenType::UNKNOWN, "unterminated quoted string"});
                break;
            }
        }
        else {
            tokens.push_back({TokenType::UNKNOWN, word});
        }
    }
    tokens.push_back({TokenType::END_OF_FILE,"" });

    // for (const auto& t : tokens) {  // for printing out tokens
    //     std::cout << "{ Type: " << tokenTypetoString(t.type)<< ", Value: \"" << t.value << "\" }\n";
    // }


    return tokens;
}

Token peek(std::vector<Token> tokens, int current){
    return tokens[current];
}

struct Job{
    std::string targetFolder;
    std::string extension;
    std::string destination;
};

Job Parser(std::vector<Token> tokens){
    Job job;
    int current = 0;
    while (current < tokens.size()){
        Token current_token = peek(tokens, current);
        if (current_token.type == TokenType::END_OF_FILE){
            break;
        }

        if (tokenTypetoString(current_token.type) != "KEYWORD"){
            std::cerr<< "Expected a command keyword, got " << current_token.value;
            break;
        }

        if (current_token.value == "target"){
            current++;
            if (current >= tokens.size() || tokens[current].type != TokenType::STRING)
            {
                std::cerr << "Syntax Error: Expected a folder path in quotes after 'target'";
                break;
            }

            job.targetFolder = tokens[current].value;
            current++;
        }

        else if (current_token.value == "grab"){
            current++;
            if (current >= tokens.size() || tokens[current].type != TokenType::STRING)
            {
                std::cerr << "Syntax Error: Expected a file extension in quotes after 'grab'";
                break;
            }

            job.extension = tokens[current].value;
            current++;
        }

        else if (current_token.value == "move"){
            current++;
            if (current >= tokens.size() || tokens[current].type != TokenType::STRING)
            {
                std::cerr << "Syntax Error: Expected a destination path in quotes after 'move'";
                break;
            }

            job.destination = tokens[current].value;
            current++;
        }

        else{
            std::cerr << "Syntax Error: unknown command '" + current_token.value + "'";
                break;
        }
       
    }

    if(job.targetFolder == "" || job.extension ==""|| job.destination==""){
            std::cerr << "Script Error: Missing command";
        }
    
    return job;
}


int executeJob(Job job){

    fs::path targetFolder = job.targetFolder;
    fs::path destination = job.destination;

    if (!fs::exists(targetFolder) || !fs::is_directory(targetFolder)) {
        std::cerr << "Invalid target folder.\n";
        return 1;
    }

    if (fs::exists(destination) && !fs::is_directory(destination)) {
        std::cerr << "Invalid destination folder.\n";
        return 1;
    }

    if(!fs::exists(destination)){
        fs::create_directory(destination);
    }

    for(const auto& path : fs::directory_iterator(targetFolder)){
        if (path.path().extension() == job.extension){
            fs::path destinationPath = destination / path.path().filename();
            fs::rename(path,destinationPath);
        }
    }    
    return 0;
}

int main(){
    std::vector<Token> tokens = Lexer(script);
    std::cout<< "\nTokening successful\n";
    Job job = Parser(tokens);
    std::cout<< "\nParsing successful\n";
    std::cout<< "-targetFolder :" + job.targetFolder + "\n-extension :" + job.extension +"\n-destination :" + job.destination << "\n";
    if (executeJob(job) == 0) {
        std::cout << "Done";
    }
    return 0;
}