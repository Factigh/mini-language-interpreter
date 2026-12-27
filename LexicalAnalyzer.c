#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>


#define MAX_ID 31 //30 + null character

const char* keywords[] = {"new","int","text","size","subs","locate",
                         "insert","override","read","write","from",
                        "to","input","prompt","output","asText","asString"};
int keywordCount=17;

int isKeyword(char* str){
    for(int i=0;i<keywordCount;i++){
        if (strcmp(str,keywords[i])==0){
            return 1;
        }
    }
    return 0;
}

int analyze(FILE* input,FILE* output){
    int c;
    int line = 1;
    int errors = 0;

    while((c=fgetc(input)) !=EOF){
        
        if (isspace(c)){ 
            if (c=='\n') line++;
            continue; //skip whitespace
        }

        if (isalpha(c)){ //Identifier or Keyword
            char buffer[MAX_ID];
            int i=0;

            buffer[i++] =c;
            while ((c=fgetc(input)) != EOF && (isalnum(c) || c=='_')){
                
                if (i>=MAX_ID-1){
                    printf("Lexical Error at line %d: Identifier is too long.\n",line);
                    return -1;
                }
                buffer[i++]= c;
            }
            
            buffer[i]='\0';
            if (c!=EOF) ungetc(c,input);

            if (isKeyword(buffer))
                fprintf(output,"Keyword(%s)\n",buffer);
            else
                fprintf(output,"Identifier(%s)\n",buffer);            
        }

        else if (isdigit(c)){ //Integer
            unsigned int value= 0;

            while (c!=EOF && isdigit(c)){
                int digit = c - '0';

                if (value> (UINT_MAX-digit)/10){
                    printf("Lexical Error at line %d: Integer overflow\n",line);
                    return -1;
                }

                value = value*10 + digit;
                c= fgetc(input);
            }
            if(c!=EOF) ungetc(c,input);
            fprintf(output,"IntConst(%u)\n",value);
        }

        else if (c=='"'){ //String
            int capacity=16;
            int current=0;

            char* buffer= malloc(capacity);
            if (!buffer) return -1;
            while ((c= fgetc(input)) != EOF && c != '"'){
                if (c=='\n') line++;

                if (current>= capacity-1){
                    capacity*= 2;
                    char* temp= realloc(buffer,capacity); //temp. pointer to prevent memory leak
                    if (!temp){
                        free(buffer);
                        return -1;
                    }
                    buffer=temp;
                }

                buffer[current++]= c;
            }

            if (c==EOF){
                printf("Lexical Error at line %d: String not closed\n",line);
                free(buffer);
                return -1;
            }
            buffer[current]='\0';
            fprintf(output,"StringConst(\"%s\")\n",buffer);

            free(buffer);
        }

        else if(c=='/'){ //Comment
            int next= fgetc(input);

            if (next=='*'){
                int prev=0;

                while ((c=fgetc(input)) !=EOF){
                    if (c=='\n') line++;

                    if (prev== '*' && c== '/') break;
                    prev = c;
                }
                if (c==EOF){
                    printf("Lexical Error at line %d: Comment not closed\n",line);
                    return -1;
                }
            }
            else{
                printf("Lexical Error at line %d: invalid /\n",line);
                return -1;
            }
        }
        
        else if(c==':'){ //Assign operator
            int next= fgetc(input);

            if (next=='='){
                fprintf(output,"Operator(:=)\n");
            }
            else{
                printf("Lexical Error at line %d: invalid :\n",line);
                return -1;
            }
        }
        else if(c=='+' || c=='-'){ // +/- operator
            fprintf(output,"Operator(%c)\n",c);
        }
        else if (c==';'){ //End Of Line
            fprintf(output,"EndOfLine\n");
        }
        else if(c==','){
            fprintf(output,"Comma\n");
        }
        else if(c=='('){ 
            fprintf(output,"OpenParanthesis\n");
        }
        else if(c==')'){
            fprintf(output,"CloseParanthesis\n");
        }
        else{
            printf("Lexical Error at line %d: unknown character %c\n",line,c);
            fprintf(output,"Unknown(%c)\n",c);
            errors++;
        }
    }

    return errors;
}

int main(int argc,char* argv[]){

    if (argc != 2) {
        printf("Usage: .\\LexicalAnalyzer <filename>\n");
        return 1;
    }

    char inputFile[256];
    char outputFile[256];

    snprintf(inputFile, sizeof(inputFile), "%s.tj", argv[1]);
    snprintf(outputFile, sizeof(outputFile), "%s.lx", argv[1]);

    FILE* in = fopen(inputFile, "r");
    FILE* out = in ? fopen(outputFile, "w") : NULL;

    if (!in || !out) {
        printf("File Error\n");
        return 1;
    }

    int errors = analyze(in, out);

    fclose(in);
    fclose(out);

    if (errors < 0) {
        printf("Lexical analysis stopped\n");
        return 1;
    }
    if (errors > 0) {
        printf("Lexical analysis done, %d error(s) found\n", errors);
        return 1;
    }

    printf("Lexical analysis done\n");
    return 0;
}