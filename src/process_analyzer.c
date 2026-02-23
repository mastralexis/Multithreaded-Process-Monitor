#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdint.h>

//=============== Constants ===============
//MAX_OFFSETS is the number of threads + 1 so the last thread knows how many bytes to read
#define MAX_OFFSETS 11
#define NUM_THREADS 10

/**
 * @brief Return codes for the program
 */
typedef enum
{
    NO_ERR,
    FILE_OPEN_ERR,
    FILE_READ_ERR,
    FILE_LSEEK_ERR,
    THREAD_CREATE_ERR,
    THREAD_JOIN_ERR,
    PAGE_SIZE_ERR,
    MUTEX_INIT_ERR,
    MUTEX_LOCK_ERR,
    MUTEX_UNLOCK_ERR
} ReturnCode;

//=============== Global Variables ===============
int fd;                         //common file descriptor for all threads
off_t offsets[MAX_OFFSETS];     //array storing offsets of each line
volatile int offsetCount = 0;   //number of offsets
int pageSize;                   //page size
pthread_mutex_t fileLock;       //mutex to lock the file 
pthread_mutex_t varLock;        //mutex to lock the global variables

//Variables that need thread synchronization
double sumCPU = 0;
double sumMEM = 0;
int sumRSS = 0; //for average
int sumVSZ = 0; //for average

//Structure to store process information of lines
typedef struct
{
    int pid;
    double cpu;
    double mem;
    int rss;
    int vsz;
    char stat[16];  //assuming status string will not exceed 15 characters
    int ppid;
} ProcessLineInfo;

//===== Function Declarations =====
/**
 * @brief Helper function that extracts the next piece of information from a buffer
 * @param str The buffer to extract the information from
 * @param buffer The buffer to store the extracted information
 * @param bufferSize The size of the buffer
 * @return The pointer to the next character in the buffer
 */
const char* extractNextInfo(const char* str, char* buffer, size_t bufferSize);

/**
 * @brief Parses a line of process information 
 *        (but it assumes the info is only in a specific order for simplicity)
 * @param line The line to parse
 * @param info The structure to store the parsed information
 */
void parseProcessLineInfo(const char* line, ProcessLineInfo *info);

/**
 * a thread function that reads a line from the file, parses the information and prints it
 * @param arg The line number to read from the file
 */
void* threadFunc(void* arg);

/**
 * @brief Extracts the offsets of each line from a file, starting from the second line
 *        until it reaches the end of file and also stores the offset of the end of file
 *        if the number of offsets exceeds the maximum, it returns 1 and closes the file
 * @param fd The file descriptor of the file
 * @param offsets The array to store the offsets
 * @param maxOffsets The maximum number of offsets to store
 * @return The number of offsets extracted
 */
int extractOffsetsFromFile(int fd, off_t offsets[], int maxOffsets);

/**
 * @brief Translates an error code to a string
 * @param code The error code to translate
 * @return The string representation of the error code
 */
const char* translateErrorCode(ReturnCode code);

int main(int argc, char** argv) 
{
    pthread_t threads[NUM_THREADS];         //threads
    int count[NUM_THREADS];                 //array to store the line number for each thread
    const char *filename = "processes.txt"; //file name
    
    fd = open(filename, O_RDONLY);          //open file for reading with error checking
    if(fd == -1) 
    {
        fprintf(stderr, "%s\n", translateErrorCode(FILE_OPEN_ERR));
        return FILE_OPEN_ERR;
    }

    //initialize mutexes with error checking and default attributes
    if(pthread_mutex_init(&fileLock, NULL) != 0) 
    {
        fprintf(stderr, "%s\n", translateErrorCode(MUTEX_INIT_ERR));
        return MUTEX_INIT_ERR;
    }
    if(pthread_mutex_init(&varLock, NULL) != 0) 
    {
        fprintf(stderr, "%s\n", translateErrorCode(MUTEX_INIT_ERR));
        pthread_mutex_destroy(&fileLock);
        return MUTEX_INIT_ERR;
    }

    pageSize = getpagesize();                   //get the page size(only on linux)
    if(pageSize == -1) 
    {
        fprintf(stderr, "%s\n", translateErrorCode(PAGE_SIZE_ERR));
        close(fd);
        return PAGE_SIZE_ERR;
    }

    //extract offsets from the file and if the number of offsets is not 11, exit the program
    offsetCount = extractOffsetsFromFile(fd, offsets, MAX_OFFSETS);
    if(offsetCount != 11) 
    {
        fprintf(stderr, "%s\n", "Error: Extracting offsets from file");
        close(fd);
        return 1;
    }

    //print the header
    printf("%-8s %-6s %-6s %-10s %-10s %-10s %-12s\n", 
       "PID", "CPU%", "MEM%", "RSS (KB)", "VSZ (KB)", "Pages", "TotalPages");

    //deploy 10 threads to read the file
    for (int i = 0; i < NUM_THREADS && i < offsetCount; i++) 
    {
        //create thread with parameter i to signify the line number
        count[i] = i;
        if (pthread_create(&threads[i], NULL, threadFunc, &count[i]) != 0) 
        {
            fprintf(stderr, "%s\n", translateErrorCode(THREAD_CREATE_ERR));
            //wait for all threads to finish 
            for (int j = 0; j < i; j++) pthread_join(threads[j], NULL);
            
            close(fd);
            return THREAD_CREATE_ERR;
        }
    }
    for (int i = 0; i < NUM_THREADS && i < offsetCount; i++) 
    {
        void* threadResult;
        if(pthread_join(threads[i], &threadResult) != 0) 
        {
            fprintf(stderr, "%s\n", translateErrorCode(THREAD_JOIN_ERR));
            close(fd);
            return THREAD_JOIN_ERR;
        }

        //if the thread exited with an error print the error and exit the program
        if((ReturnCode)(intptr_t)threadResult != NO_ERR) 
        {
            printf("Thread %d exited with: %s\n", i, translateErrorCode((ReturnCode)threadResult));
            return (ReturnCode)threadResult;
        }
    }

    //calculate the average
    double avgRSS = (double) sumRSS / NUM_THREADS;
    double avgVSZ = (double) sumVSZ / NUM_THREADS;

    printf("\nSUM CPU%%: %.2f\n", sumCPU);
    printf("SUM MEM%%: %.2f\n", sumMEM);
    printf("RSS AVERAGE: %.2f\n", avgRSS);
    printf("VSZ AVERAGE: %.2f\n", avgVSZ);

    //clean up (it isn't nessesary for the program but it't good practice)
    pthread_mutex_destroy(&varLock);
    pthread_mutex_destroy(&fileLock);
    close(fd);
    return NO_ERR;
}

const char* extractNextInfo(const char* str, char* buffer, size_t bufferSize)
{
    while (*str == ' ') str++; //skip spaces

    //put characters into buffer until it reaches a space or null character or buffer is full 
    size_t i = 0;
    while (*str != '\0' && *str != ' ' && i < bufferSize - 1) buffer[i++] = *str++;
    buffer[i] = '\0'; //null-terminate the string

    return str;       //return the pointer to the next character
}

void parseProcessLineInfo(const char* line, ProcessLineInfo *info)
{
    char tempBuffer[32];        //temporary buffer to store each parsed value
    
    //parse pid
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));   //extract the next value from the line and store it in tempBuffer
    info->pid = atoi(tempBuffer); //convert to integer

    //parse cpu
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));
    info->cpu = atof(tempBuffer); //convert to double

    // MEM
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));
    info->mem = atof(tempBuffer); 

    // RSS
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));
    info->rss = atoi(tempBuffer); 

    // VSZ
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));
    info->vsz = atoi(tempBuffer); 

    // STAT
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));   
    strncpy(info->stat, tempBuffer, sizeof(info->stat) - 1);    //copy the string to the struct
    info->stat[sizeof(info->stat) - 1] = '\0';                  //null-terminate

    // PPID
    line = extractNextInfo(line, tempBuffer, sizeof(tempBuffer));
    info->ppid = atoi(tempBuffer); 
}

int extractOffsetsFromFile(int fd, off_t offsets[], int maxOffsets)
{
    char c;
    off_t offset = 0;
    while(read(fd, &c, 1) == 1) //read file byte by byte
    {
        //if '\n' is found store the offset to the array
        if (c == '\n') 
        {
            //store 11 offsets
            if (offsetCount < MAX_OFFSETS)
            { 
                offsets[offsetCount++] = offset + 1;   //store the offset and increment the count
            }
            else 
            {
                fprintf(stderr, "Exceeded maximum number of supported lines\n");
                close(fd);
                return 1;
            }
        }
        offset++;
    }
    return offsetCount;
}

const char* translateErrorCode(ReturnCode code)
{
    switch (code)
    {
        case NO_ERR:            return "Success";
        case FILE_OPEN_ERR:     return "Error opening file";
        case FILE_READ_ERR:     return "Error reading file";
        case FILE_LSEEK_ERR:    return "Error seeking file";
        case THREAD_CREATE_ERR: return "Error creating thread";
        case THREAD_JOIN_ERR:   return "Error joining thread";
        case PAGE_SIZE_ERR:     return "Error getting page size";
        case MUTEX_INIT_ERR:    return "Error initializing mutex";
        case MUTEX_LOCK_ERR:    return "Error locking mutex";
        case MUTEX_UNLOCK_ERR:  return "Error unlocking mutex";
        default:                return "Unknown error";
    }
}

void* threadFunc(void* arg) 
{
    int lineNumber = *(int*)arg;
    char buffer[256];       //buffer to store the line [256] is enough for the line to avoid dynamic memory allocation 
    ssize_t bytesRead;      //number of bytes read from the file
    
    if(pthread_mutex_lock(&fileLock) != 0)              //lock the mutex before accessing the file(with error checking)
    {
        fprintf(stderr, "%s\n", translateErrorCode(MUTEX_LOCK_ERR));
        pthread_exit((void*)(intptr_t)MUTEX_LOCK_ERR);
    }  

    if(lseek(fd, offsets[lineNumber], SEEK_SET) == -1)  //seek to the offset with the offset array
    {
        fprintf(stderr, "%s\n", translateErrorCode(FILE_LSEEK_ERR));
        pthread_mutex_unlock(&fileLock);                //unlock the mutex before returning(without error check the program is ending execution)
        pthread_exit((void*)(intptr_t)FILE_LSEEK_ERR);
    }

    //read the line from the file
    bytesRead = read(fd, buffer, offsets[lineNumber + 1] - offsets[lineNumber]);
    if(bytesRead == -1) 
    {
        fprintf(stderr, "%s\n", translateErrorCode(FILE_READ_ERR));
        pthread_mutex_unlock(&fileLock);        //unlock the mutex before returning
        pthread_exit((void*)(intptr_t)FILE_READ_ERR);
    }
    buffer[bytesRead] = '\0';                   //null-terminate the string
    if(pthread_mutex_unlock(&fileLock) !=0)     //unlock the mutex after accessing the file
    {
        fprintf(stderr, "%s\n", translateErrorCode(MUTEX_UNLOCK_ERR));
        pthread_exit((void*)(intptr_t)MUTEX_UNLOCK_ERR);
    }
    
    ProcessLineInfo info;                           //parsed information
    parseProcessLineInfo(buffer, &info);            //parse the line into the struct
    
    int pages = info.rss / (pageSize / 1024);       //calculate the number of pages
    int totalPages = info.vsz / (pageSize / 1024);  //calculate the total number of pages

    if(pthread_mutex_lock(&varLock) != 0)           //lock the mutex before updating the variables
    {
        fprintf(stderr, "%s\n", translateErrorCode(MUTEX_LOCK_ERR));
        pthread_exit((void*)(intptr_t)MUTEX_LOCK_ERR);
    }          
    //calculate the sum of CPU, MEM, RSS, VSZ
    sumCPU += info.cpu;
    sumMEM += info.mem;
    sumRSS += info.rss;
    sumVSZ += info.vsz; 
    if(pthread_mutex_unlock(&varLock) != 0)         //unlock the mutex after updating the variables
    {
        fprintf(stderr, "%s\n", translateErrorCode(MUTEX_UNLOCK_ERR));
        pthread_exit((void*)(intptr_t)MUTEX_UNLOCK_ERR);
    }      

    printf("%-8d %-6.2f %-6.2f %-10d %-10d %-10d %-12d\n", 
        info.pid, info.cpu, info.mem, info.rss, info.vsz, pages, totalPages);

    pthread_exit((void*)(intptr_t)NO_ERR);
}
