#ifndef NVM_H
#define NVM_H

#include <Arduino.h>

class Nvm {
public:
    Nvm();
    ~Nvm();

    int getIntValue(const char *key) const;
    String & getStringValue(const char *key) const;

private:
    // Add private members as needed
};

#endif // NVM_H