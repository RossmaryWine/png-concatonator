#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <arpa/inet.h>
#include "png_util/lab_png.h"
#include "png_util/crc.h"
#include "png_util/zutil.h"


#define BUF_LEN  (256*16)
#define BUF_LEN2 (256*32)


int get_png_data_IHDR(struct data_IHDR *out, FILE *fp, long offset, int whence);
int get_png_data_IHDR_mine(struct data_IHDR *out, FILE *fp);
int get_png_chunks(simple_PNG_p out, FILE* fp, long offset, int whence);
int get_png_chunks_mine(simple_PNG_p out, chunk_p c[3]);
int get_png_heightt(FILE *fd);
chunk_p get_chunk(FILE *fp);


/*typedef struct chunk {
    U32 length;  /* length of data in the chunk, host byte order 
    U8  type[4]; /* chunk type 
    U8  *p_data; /* pointer to location where the actual data are 
    U32 crc;     /* CRC field  
} *chunk_p;*/

/* A simple PNG file format, three chunks only
typedef struct simple_PNG {
    struct chunk *p_IHDR;
    struct chunk *p_IDAT;  /* only handles one IDAT chunk
    struct chunk *p_IEND;
} *simple_PNG_p;*/

/* note that there are 13 Bytes valid data, compiler will padd 3 bytes to make
   the structure 16 Bytes due to alignment. So do not use the size of this
   structure if you need the actual data size, use 13 Bytes (i.e DATA_IHDR_SIZE macro).
 
typedef struct data_IHDR {// IHDR chunk data field
    U32 width;        /* width in pixels, big endian   
    U32 height;       /* height in pixels, big endian  
    U8  bit_depth;    /* num of bits per sample or per palette index.
                         valid values are: 1, 2, 4, 8, 16 
    U8  color_type;   /* =0: Grayscale; =2: Truecolor; =3 Indexed-color
                         =4: Greyscale with alpha; =6: Truecolor with alpha 
    U8  compression;  /* only method 0 is defined for now 
    U8  filter;       /* only method 0 is defined for now 
    U8  interlace;    /* =0: no interlace; =1: Adam7 interlace 
} *data_IHDR_p;*/

int get_png_heightt(FILE *fd){
    U8 buf[4];
    uint32_t tru = 0;
    fseek(fd, 20, SEEK_SET);
    fread(buf, 1, 4, fd);
    memcpy(&tru, buf, 4);
    return ntohl(tru);
}

int get_png_widthh(FILE *fd){
    U8 buf[4];
    uint32_t tru = 0;
    fseek(fd, 16, SEEK_SET);
    fread(buf, 1, 4, fd);
    memcpy(&tru, buf, 4);
    return ntohl(tru);
}

int get_png_data_IHDR_mine(struct data_IHDR *out, FILE *fp){ //populate IHDR chunks specifically, different than norm chunks

    U8 buf_wid[4];
    uint32_t width = 0;
    U8 buf_hei[4];
    uint32_t height = 0;

    fseek(fp, 8 + 4 + 4, SEEK_SET); //sig + chunk name + size of chunk
    fread(buf_wid, 1, 4, fp);
    memcpy(&width, buf_wid, 4);
    out->width = ntohl(width);

    fread(buf_hei, 1, 4, fp);
    memcpy(&height, buf_hei, 4);
    out->height = ntohl(height);

    fread(&out->bit_depth, 1, 1, fp);

    fread(&out->color_type, 1, 1, fp);
    fread(&out->compression, 1, 1, fp);
    fread(&out->filter, 1, 1, fp);
    fread(&out->interlace, 1, 1, fp);


    return 0;
}

int get_png_chunks_mine(simple_PNG_p out, chunk_p c[3]){ //populate the png chunks, might use at the end
    
    out->p_IHDR = c[0];
    out->p_IDAT = c[1];
    out->p_IEND = c[2];

    return 0;
}

chunk_p get_chunk(FILE *fp){ //populate a single chunk, rember that fread auto advances
    U8 buf_length[4];
    U32 lengthh = 0;
    U8 buf_type[4];
    U8 buf_crc[4];
    U32 CRC;
    chunk_p CHUNKK = malloc(sizeof(struct chunk));
    if (!CHUNKK) {
        perror("malloc failed for chunk");
        return NULL;
    }

    fread(buf_length, 1, 4, fp); 
    memcpy(&lengthh, buf_length, 4);
    CHUNKK->length = ntohl(lengthh);

    fread(buf_type, 1, 4, fp);
    memcpy(CHUNKK->type, buf_type, 4);

    U8 *buf_dat = malloc(CHUNKK->length);
    memset(buf_dat, 0, CHUNKK->length);
    fread(buf_dat, 1, CHUNKK->length, fp);
    CHUNKK->p_data = buf_dat;

    fread(buf_crc, 1, 4, fp);
    memcpy(&CRC, buf_crc, 4);
    CHUNKK->crc = ntohl(CRC);
    
    return CHUNKK;
}


int main(int argc, char *argv[]){

    chunk_p PURE_CHUNKS[50]; //for png IDAT storage, maybe change to [argc]
    chunk_p CHUNKS[3];  //general storage, used to loop through files and populate chunks
    U8 *inf_IDAT = NULL; //inflated concatonated idat buffer storage
    U8 *def_IDAT = NULL; //deflated idat chunk for the final PNG after concatonation
    data_IHDR_p IHDR_CHUNK = malloc(sizeof(struct data_IHDR)); //init
    if(IHDR_CHUNK == NULL){
        printf("malloc failure!\n");
        return 1;
    }
    chunk_p IHDR_CHUNK_SIMPLE = NULL; //gets overwritten immediately
    chunk_p IEND_CHUNK = NULL; //gets overwritten immediately
    simple_PNG_p PNG = malloc(sizeof(struct simple_PNG)); //might not need
    if(PNG == NULL){
        printf("malloc failure!\n");
        return 1;
    }
    int tot_height = 0;
    int width = 0;
    int res = 0;
    size_t offset = 0; //used as a pos indicator during concatenation

    /*loop through all files to get IHDR, IEND and all IDAT, also some calcs needed later*/
    for(int counter = 1;counter < argc;counter++){ //loop thru all files
        FILE *fd = fopen(argv[counter], "rb"); //DO NOT USE wb+, w WIPES EVERYTHING IN THE FILE
        if(fd == NULL){
            printf("Error: %s is not a valid PNG file.\n", argv[1]);
            return 1;
        }

        tot_height += get_png_heightt(fd); //get final hieght thru this
        //printf("%d, curr height\n", get_png_heightt(fd)); //test
        //printf("%d, tot height\n", tot_height); //test

        
        if(counter == 1){ //hold on to the IHDR of the first img
            get_png_data_IHDR_mine(IHDR_CHUNK, fd);
            width = get_png_widthh(fd);
            //printf("%d, size of first image, subject to change\n", IHDR_CHUNK->height); //test
        }

        fseek(fd, 8, SEEK_SET); //skip sig and reset pos indicator

        for(int i=0;i<3;i++){ //populate all chunks of all png

            CHUNKS[i] = get_chunk(fd);
            if(counter == 1 && i == 0){ //alternate chunk for ihdr for ease of later crc calc
                IHDR_CHUNK_SIMPLE = CHUNKS[0];
            }
            if(counter == 1 && i == 2){ //keep iend of first png
                IEND_CHUNK = CHUNKS[2];
                //printf("%d, this is iend length\n", IEND_CHUNK->length); //test
            }
        }

        //res = get_png_chunks_mine(PNG, CHUNKS);

        PURE_CHUNKS[counter - 1] = CHUNKS[1]; //change later for file names
        //printf("%d, length for idat\n", PURE_CHUNKS[counter - 1]->length); //test
        //printf("%u\n", PNG->p_IDAT->p_data); //test
        if(counter != 1){ //needlessly complex, anything that isn't the first img gets ihdr and iend freed
            for(int i=0;i<3;i++){
                if(i != 1){
                    free(CHUNKS[i]->p_data);
                    free(CHUNKS[i]);
                }
            }
        }
        fclose(fd);
    }
    size_t sizee = tot_height*(1+(4*width)); //security to typecast size_t
    inf_IDAT = malloc(sizee); //setting up the size of the storage of uncompressed data
    if(inf_IDAT == NULL){
        printf("malloc failure!\n");
        return 1;
    }

    /*put all idat data into single buf*/
    for(int i =1;i < argc;i++){
        U8 *raw_buf = malloc(1000000); //big enough size, might change to idhr dimensions
        if(raw_buf == NULL){
            printf("malloc failure!\n");
            return 1;
        }
        U64 buf_len = 0;

        /*inflating data to concatonate*/
        int temp = mem_inf(raw_buf, &buf_len, PURE_CHUNKS[i - 1]->p_data, PURE_CHUNKS[i - 1]->length);
        // empty buffer, the returned unbuffered length, compressed data to be processed, og length
        if (temp == 0) { /* success */
            printf("og length = %u, inflated length = %lu\n", \
               PURE_CHUNKS[i - 1]->length, buf_len);
        } else { /* failure */
            fprintf(stderr,"mem_def failed. ret = %d.\n", temp);
        }

        /*concatonate*/
        memcpy(inf_IDAT + offset, raw_buf, buf_len);
        offset += buf_len;
        printf("%u position\n", offset);
        free(raw_buf);
    }

    /*putting together the concatonated image*/

    /*putting together the IDAT chunk*/
    U64 sizee_raw = tot_height*(1 + 4*width);
    U64 sizee_def = sizee_raw + (sizee_raw/1000) + 13; //worst case senario + overhead for compression
    def_IDAT = malloc(sizee_def);
    if(!def_IDAT){
        printf("malloc err!\n");
        return 1;
    }

    /*deflating the concatonated value*/
    U64 out_len = sizee_def; 
    //weird ass var, mem_def needs an informer on how much space is available, later this var is changed to reflect wat size was actually put into the buffer
    int res_def = mem_def(def_IDAT, &sizee_def, inf_IDAT, sizee_raw, Z_DEFAULT_COMPRESSION);
    if (res_def == 0) { /* success */
            printf("inf length = %u, def length = %lu\n", \
               sizee_raw, sizee_def);
        } else { /* failure */
            fprintf(stderr,"mem_def failed. ret = %d.\n", res_def);
    }

    U32 out_size = (U32)sizee_def;
    U32 final_chunk_length = out_size + 12;
    U8 *final_IDAT = malloc(final_chunk_length);
    if(!final_IDAT){
        printf("malloc err!\n");
        return 1;
    }

    // making the Idat chunk
    U32 temp2 = htonl((U32)out_size);
    memcpy(final_IDAT, &temp2, 4);
    memcpy(final_IDAT + 4, "IDAT", 4);
    memcpy(final_IDAT + 8, def_IDAT, out_size);
    U32 crc_res = crc(final_IDAT + 4, 4 + out_size); //crc needs the title of the chunk and pure data only
    U32 crc_tru = htonl(crc_res);
    printf("crc_val = %u\n", crc_res);
    memcpy(final_IDAT + 8 + out_size, &crc_tru, 4);

    //updating the IHDR chunk
    IHDR_CHUNK->height = tot_height;
    IHDR_CHUNK->width  = htonl(IHDR_CHUNK->width);//convert to 
    IHDR_CHUNK->height = htonl(IHDR_CHUNK->height);
    free(IHDR_CHUNK_SIMPLE->p_data); //obsolete ihdr values
    IHDR_CHUNK_SIMPLE->p_data = malloc(13);
    if (!IHDR_CHUNK_SIMPLE->p_data) {
        perror("malloc failed");
        exit(1);
    }
    memcpy(IHDR_CHUNK_SIMPLE->p_data, IHDR_CHUNK, 13); //new value in
    
    U8 buf_tem[17];
    memcpy(buf_tem, IHDR_CHUNK_SIMPLE->type, 4);
    memcpy(buf_tem + 4, IHDR_CHUNK_SIMPLE->p_data, 13);

    U32 crc_IHDR = crc(buf_tem, 4 + IHDR_CHUNK_SIMPLE->length); //type + pure data
    IHDR_CHUNK_SIMPLE->crc = crc_IHDR;

    
    /*Writing to all.png*/

    uint8_t png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10}; //init 8 bit sig
    FILE *fd_out = fopen("all.png", "wb");
    fwrite(png_sig, 1, 8, fd_out);

    //add IHDR
    U32 length_h = htonl(IHDR_CHUNK_SIMPLE->length);
    fwrite(&length_h, 4, 1, fd_out);
    fwrite(IHDR_CHUNK_SIMPLE->type, 1, 4, fd_out);
    fwrite(IHDR_CHUNK_SIMPLE->p_data, 1, IHDR_CHUNK_SIMPLE->length, fd_out);
    U32 crc_h = htonl(IHDR_CHUNK_SIMPLE->crc);
    fwrite(&crc_h, 4, 1, fd_out);

    //add IDAT
    fwrite(final_IDAT, 1, out_size + 12, fd_out);

    //add IEND
    U32 len_iend_h = htonl(IEND_CHUNK->length);
    fwrite(&len_iend_h, 4, 1, fd_out);
    fwrite(IEND_CHUNK->type, 1, 4, fd_out);
    fwrite(IEND_CHUNK->p_data, 1, IEND_CHUNK->length, fd_out);
    U32 crc_iend_h = htonl(IEND_CHUNK->crc);
    fwrite(&crc_iend_h, 4, 1, fd_out);

    fclose(fd_out);

    // freeing stuff
    free(def_IDAT);
    free(final_IDAT);

    // Free IEND
    free(IEND_CHUNK->p_data);
    free(IEND_CHUNK);

    // free IHDR
    free(IHDR_CHUNK);
    free(IHDR_CHUNK_SIMPLE->p_data);
    free(IHDR_CHUNK_SIMPLE);

    // Free all stored IDATs
    for (int i = 0; i < argc - 1; i++) {
        free(PURE_CHUNKS[i]->p_data);
        free(PURE_CHUNKS[i]);
    }

    //fclose() line somewhere
    //free(PNG); //for the final png struct ptr eventually

    return 0;
}

