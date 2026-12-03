//Assignment 4
//Alhan Walli
//Aryan Minhas
//Group 30

#include <stdio.h>
#include <stdlib.h>
//for O_RDONLY and open()
#include <fcntl.h>     
//for mmap and munmap 
#include <sys/mman.h>    
//for close()
#include <unistd.h> 
//for memcpy()     
#include <string.h>      

/*--------------------------Constants------------------------*/

//we know the following
//physical memory size = 2^15 = 32768 bytes
//page size = 256 bytes
//frame size = 256 bytes
//logical address space = 2^16 = 65536 bytes

//max 5 digits in labaddr.text exlcuding the newline character therefore we have buffer size 7
#define BUFFER_SIZE 7
//number of offset bits for a 256-byte page
#define OFFSET_BITS 8
//size of page (given in task sheet)
#define PAGE_SIZE 256
//= page size - 1 
#define OFFSET_MASK 255
//Number of pages = logical address space / page size = 65536 / 256 = 256
#define PAGES 256
//Number of frames = physical memory size / frame size = 32768 / 256 = 128
#define FRAMES 128
//size of backing store: 256 pages * 256 bytes per page = 65536 bytes
#define BACKING_STORE_SIZE 65536
//TLB size
#define TLB_SIZE 16
//pointer to the start of the memory-mapped file, then we can move through bytes
signed char *mmapfptr;

/*----------------------------TLB Struct + Functions-------------------*/

//TLB struct
//each entry will have page number and frame number
typedef struct {
    int page;
    int frame;
} TLBentry;

//TLB search function
//We are given a page number and we have to check it exists in TLB
int search_TLB(TLBentry tlb[], int page_number) {

    //Go through all 16 TLB entries
    for (int i = 0; i < TLB_SIZE; i++) {

        //If check if the page number in the TLB entry matches the given page number
        if (tlb[i].page == page_number) {
            //if so we return the frame number from the TLB entry
            return tlb[i].frame;
        }
    }
    //If page not found return -1
    return -1;
}

//TLB add function
//We are given a page number and frame number and we have to add it to the TLB
//The function also takes a pointer to the next TLB entry to use for FIFO replacement
void TLB_Add(TLBentry tlb[], int page_number, int frame_number, int *next) {

    //Store page number in the next TLB entry
    tlb[*next].page = page_number;

    //Store frame number in the next TLB entry
    tlb[*next].frame = frame_number;

    //Move the next pointer using FIFO replacement policy
    //If all 16 entries are used we overwrite the oldest entry (done through modulo operation)
    *next = (*next + 1) % TLB_SIZE;
}

//TLB update function
//This is used when page fault but physical memory is full and we have to delete a page
//Function takes the old page content, the new page number, frame number and pointer to next TLB entry
void TLB_Update(TLBentry tlb[], int old_page, int page_number,
                int frame_number, int *next) {

    //We first look through all of the TLB for the old page number
    for (int i = 0; i < TLB_SIZE; i++) {

        //Check if the old page number is in the TLB
        if (tlb[i].page == old_page) {

            //Update the page number and frame in the TLB entry with the new page number
            tlb[i].page = page_number;
            tlb[i].frame = frame_number;
            return;
        }
    }
    //If the old page was not found in the TLB this means we have to add new entry
    //Just call TLB Add
    TLB_Add(tlb, page_number, frame_number, next);
}

/*-------------------------------Main Function----------------------------*/

int main(void)
{

    /*---------------Opening BACKING_STORE.bin using mmap--------------------*/

    //open the file BACKING_STORE.bin using open() system call
    int mmapfile_fd = open("BACKING_STORE.bin", O_RDONLY);

    //error case when the file cannot be opened
    if (mmapfile_fd == -1) {
        printf("Could not open BACKING_STORE.bin");
        return 1;
    }

    //printf("Opened BACKING_STORE.bin successfully!\n");

    //use mmap() to map the file into memory
    //we use backing_store_size size as the length of mapping from mapped file
    mmapfptr = mmap(0, BACKING_STORE_SIZE, PROT_READ, MAP_PRIVATE, mmapfile_fd, 0);

    //error handling if mmap() fails
    if (mmapfptr == MAP_FAILED) {
        printf("Could not map BACKING_STORE.bin");
        close(mmapfile_fd);
        return 1;
    }

    /*---------------Opening addresses.text and creating buffer for fgets---------------------*/

    //open the file addresses.txt using fopen
    FILE *fptr = fopen("addresses.txt", "r");

    //if we cannot open addresses.txt
    //We will also have to close the memory-mapped file and unmap it before returning
    if (fptr == NULL) {
        printf("Could not open addresses.txt\n");
        fclose(fptr);
        munmap(mmapfptr, BACKING_STORE_SIZE);
        close(mmapfile_fd);
        return 1;
    }   

    //create a buffer
    //when using fgets we need a buffer size
    //each line will be read into buffer then further calculations preformed
    char buff[BUFFER_SIZE];

    /*-----------------Creating physical memory & page table---------------------*/

    //Create physical memory array to hold the signed bytes.
    //Each frame is 256 bytes and there are 128 frames, so physical memory is 32768 bytes.
    signed char physical_memory[FRAMES * PAGE_SIZE];

    //array to tell us which page is currently stored in each frame
    int frame_to_page[FRAMES];

    //next frame to use for page faults
    int next_frame = 0;

    //total frames used in physical memory
    //from 0 to 127 when it reaches 128 we know physical memory is full
    int frames_used = 0;

    //For statistics this is number of total page faults and total addresses
    int page_faults = 0;
    int total_addresses = 0;

    //create page table
    int page_table[PAGES];
    //set all page table entries to -1 to show that they arent in physical memory yet
    for (int i = 0; i < PAGES; i++) {
        page_table[i] = -1; 
    }

    /*------------------TLB initialization------------------------------------*/

    //Start with creating 16 entries for TLB
    TLBentry tlb[TLB_SIZE];

    //Initialize all TLB entries to -1 (they are empty)
    for (int i = 0; i < TLB_SIZE; i++) {
        tlb[i].page = -1;
        tlb[i].frame = -1;
    }

    //next tlb entry 
    int next = 0;
    //total tlb hits for statistics
    int tlb_hits = 0;

    /*------------------Virtual address to physical address processing-------------- */

    while (fgets(buff, BUFFER_SIZE, fptr) != NULL) {
        //get the virutal address, use strtoul to convert text to a number
        unsigned int virtual_address = (unsigned int)strtoul(buff, NULL, 10);
        //calculate the page number using bitwise right shift operator and offset bits
        unsigned int page_number = virtual_address >> OFFSET_BITS;
        //calculate the offset using bitwise AND operator and offset mask
        unsigned int offset = virtual_address & OFFSET_MASK;

        //Error check for page numbers that are outside the range of the page table
        //If there is an error we print error message and close file.
        if (page_number >= PAGES) {
            fprintf(stderr, "Address %u is outside the program's 256 pages.\n",virtual_address);
            fclose(fptr);
            return 1;
        }

        /*-----------------------Page Faults & TLB ----------------------------*/

        //Use the TLB to check if the page number is already in TLB 
        int frame_number = search_TLB(tlb, page_number);

        //If the page number is found in the TLB we have a TLB hit
        if (frame_number != -1) {
            //increment the tlb_hits counter for statistics
            //we already know the frame number from the search
            tlb_hits++;
        } else {
            //TLB miss
            //We check the page table
            //Case if page number not in physical memory
            //This means page fault
            if (page_table[page_number] == -1) {
                //We know this is page fault so we increment counter
                page_faults++;

                //set the frame number to the next frame to use
                frame_number = next_frame;

                //page number that is being evicted from physical memory (if any)
                int old_page = -1;

                //Case if physical memory is full and we need to evict a page
                //In this case we have used all 128 frames
                //frame_number will be the next frame
                //Then we get the page number that is stored in the frame we are going to use
                //And wipe the page table entry for the evicted page to -1 to tell us it is no longer in physical memory
                if (frames_used == FRAMES) {
                    old_page = frame_to_page[frame_number];
                    page_table[old_page] = -1;

                } else {
                    //If there is a free frame we just increment the counter
                    frames_used++;
                }

                //copy the requested page from backing store into physical memory
                memcpy(physical_memory + frame_number * PAGE_SIZE,mmapfptr + page_number * PAGE_SIZE,PAGE_SIZE);

                //update page table with the new page number and frame number
                page_table[page_number] = frame_number;

                //update the frame_to_page array to tell us which page is currently stored in the frame
                frame_to_page[frame_number] = page_number;

                //FIFO replacement policy: increment next_frame to point to the next frame to use
                next_frame = (next_frame + 1) % FRAMES;

                //check if we have removed a page from physical memory
                if (old_page != -1) {

                    //If so call the TLB update function to update the TLB with the new page number and frame number
                    TLB_Update(tlb, old_page, page_number,frame_number, &next);

                } else {

                    //If we have not removed a page from physical memory we just add the new page number and frame number to the TLB
                    TLB_Add(tlb, page_number, frame_number, &next);
                }

            } else {
                //If the page number is in the page table we just get the frame number from the page table
                frame_number = page_table[page_number];
                //Add the page number and frame number to the TLB
                TLB_Add(tlb, page_number, frame_number, &next);

            }

        }

        /*----------Calculating Physicall Adress & Printing Results---------------*/

        //calculate physical address using formula in task sheet
        unsigned int physical_address = (frame_number << OFFSET_BITS) | offset;
        //get the content of the physical address from physical memory
        int value = physical_memory[physical_address];
        //increment total addresses counter
        total_addresses++;
        //print results
        printf("Virtual address: %u Physical address = %u Value=%d\n",
            virtual_address, physical_address, value);
    }

    /*--------------Printing Statistics--------------------*/
    printf("Total addresses = %d\n", total_addresses);
    printf("Page_faults = %d\n", page_faults);
    printf("TLB Hits = %d\n", tlb_hits);

    /*-----------------Closing/Unmapping the files----------------------*/

     // Unmap the memory-mapped file
    int unmap_result = munmap(mmapfptr, BACKING_STORE_SIZE);

    // Check if unmapping failed
    if (unmap_result == -1) {
        printf("Could not unmap numbers.bin\n");
        close(mmapfile_fd);
        return 1;
    }

    //close the BACKING_STORE.bin file
    close(mmapfile_fd);

    //close the addresses.txt file
    fclose(fptr);


}
