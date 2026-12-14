#include "fling.hpp"
int main(int argc,char**argv){
  try { fling::runFile(argv[1]); }
  catch (const fling::SyntaxError& e) { std::cout << "[SyntaxError " << e.line << ":" << e.column << "] " << e.what() << "\n"; return 3; }
  catch (const std::exception& e) { std::cout << "[std::exception] " << e.what() << "\n"; return 4; }
  return 0; }
