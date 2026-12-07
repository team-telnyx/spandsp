/*
 * SpanDSP - a series of DSP components for telephony
 *
 * t4_tx_page_header_tests.c - Tests for the page header stamped by the T.4 transmitter.
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2, as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 675 Mass Ave, Cambridge, MA 02139, USA.
 */

/*! \page t4_tx_page_header_tests_page T.4 page header tests
\section t4_tx_page_header_tests_page_sec_1 What does it do
These tests send a blank page with a page header through the T.4 transmitter,
decode it with the T.4 receiver, and check that the whole header text, up to
the page number at its right hand end, is drawn into the header rows.
*/

#if defined(HAVE_CONFIG_H)
#include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <tiffio.h>

//#if defined(WITH_SPANDSP_INTERNALS)
#define SPANDSP_EXPOSE_INTERNAL_STRUCTURES
//#endif

#include "spandsp.h"

#define IN_FILE_NAME        "t4_tx_page_header_in.tif"
#define PAGE_WIDTH          1728
#define PAGE_ROWS           200
#define GLYPH_WIDTH         16
#define GLYPH_ROWS          16
#define HEADER_INFO         "From:"
#define LOCAL_IDENT         "+15551234567"

typedef struct
{
    int rows;
    int header_rows;
    int rightmost_black;
} capture_t;

static int make_blank_page(const char *file, float y_resolution)
{
    TIFF *tiff;
    uint8_t row[PAGE_WIDTH/8];
    int i;

    if ((tiff = TIFFOpen(file, "w")) == NULL)
        return -1;
    /*endif*/
    TIFFSetField(tiff, TIFFTAG_IMAGEWIDTH, PAGE_WIDTH);
    TIFFSetField(tiff, TIFFTAG_IMAGELENGTH, PAGE_ROWS);
    TIFFSetField(tiff, TIFFTAG_BITSPERSAMPLE, 1);
    TIFFSetField(tiff, TIFFTAG_SAMPLESPERPIXEL, 1);
    TIFFSetField(tiff, TIFFTAG_COMPRESSION, COMPRESSION_CCITT_T6);
    TIFFSetField(tiff, TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_MINISWHITE);
    TIFFSetField(tiff, TIFFTAG_FILLORDER, FILLORDER_LSB2MSB);
    TIFFSetField(tiff, TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    TIFFSetField(tiff, TIFFTAG_ROWSPERSTRIP, PAGE_ROWS);
    TIFFSetField(tiff, TIFFTAG_RESOLUTIONUNIT, RESUNIT_INCH);
    TIFFSetField(tiff, TIFFTAG_XRESOLUTION, 204.0f);
    TIFFSetField(tiff, TIFFTAG_YRESOLUTION, y_resolution);
    TIFFSetField(tiff, TIFFTAG_SUBFILETYPE, FILETYPE_PAGE);
    TIFFSetField(tiff, TIFFTAG_PAGENUMBER, 0, 1);
    memset(row, 0, sizeof(row));
    for (i = 0;  i < PAGE_ROWS;  i++)
    {
        if (TIFFWriteScanline(tiff, row, i, 0) < 0)
        {
            TIFFClose(tiff);
            return -1;
        }
        /*endif*/
    }
    /*endfor*/
    TIFFWriteDirectory(tiff);
    TIFFClose(tiff);
    return 0;
}
/*- End of function --------------------------------------------------------*/

static int row_write_handler(void *user_data, const uint8_t buf[], size_t len)
{
    capture_t *c;
    int i;
    int bit;

    c = (capture_t *) user_data;
    if (len == 0)
        return 0;
    /*endif*/
    if (c->rows < c->header_rows)
    {
        /* Bilevel rows are packed MSB first, with 1 for black */
        for (i = (int) len - 1;  i >= 0;  i--)
        {
            if (buf[i])
            {
                for (bit = 0;  bit < 8;  bit++)
                {
                    if ((buf[i] & (1 << bit)))
                        break;
                    /*endif*/
                }
                /*endfor*/
                if (i*8 + 7 - bit > c->rightmost_black)
                    c->rightmost_black = i*8 + 7 - bit;
                /*endif*/
                break;
            }
            /*endif*/
        }
        /*endfor*/
    }
    /*endif*/
    c->rows++;
    return 0;
}
/*- End of function --------------------------------------------------------*/

static int send_page(const char *label, float y_resolution, int y_repeats)
{
    t4_tx_state_t *send_state;
    t4_rx_state_t *receive_state;
    capture_t capture;
    uint8_t block[1024];
    int len;
    int end_of_page;
    int end_marks;
    int last_char;
    int min_rightmost;

    printf("Testing the page header at %s resolution\n", label);
    if (make_blank_page(IN_FILE_NAME, y_resolution))
    {
        printf("Failed to create '%s'\n", IN_FILE_NAME);
        return -1;
    }
    /*endif*/
    if ((send_state = t4_tx_init(NULL, IN_FILE_NAME, -1, -1)) == NULL)
    {
        printf("Failed to init T.4 send\n");
        return -1;
    }
    /*endif*/
    t4_tx_set_local_ident(send_state, LOCAL_IDENT);
    t4_tx_set_header_info(send_state, HEADER_INFO);
    t4_tx_set_header_overlays_image(send_state, false);
    if ((receive_state = t4_rx_init(NULL, NULL, T4_COMPRESSION_T4_1D)) == NULL)
    {
        printf("Failed to init T.4 receive\n");
        t4_tx_free(send_state);
        return -1;
    }
    /*endif*/
    memset(&capture, 0, sizeof(capture));
    capture.header_rows = GLYPH_ROWS*y_repeats;
    capture.rightmost_black = -1;
    t4_rx_set_row_write_handler(receive_state, row_write_handler, &capture);

    if (t4_tx_set_tx_image_format(send_state,
                                  T4_COMPRESSION_T4_1D,
                                  T4_SUPPORT_WIDTH_215MM
                                | T4_SUPPORT_LENGTH_US_LETTER
                                | T4_SUPPORT_LENGTH_UNLIMITED,
                                  T4_RESOLUTION_R8_STANDARD
                                | T4_RESOLUTION_R8_FINE,
                                  0) < 0)
    {
        printf("Failed to set the T.4 transmit format\n");
        t4_tx_free(send_state);
        t4_rx_free(receive_state);
        return -1;
    }
    /*endif*/
    t4_rx_set_rx_encoding(receive_state, T4_COMPRESSION_T4_1D);
    if (t4_tx_start_page(send_state))
    {
        printf("Failed to start the T.4 transmit page\n");
        t4_tx_free(send_state);
        t4_rx_free(receive_state);
        return -1;
    }
    /*endif*/
    t4_rx_set_x_resolution(receive_state, t4_tx_get_tx_x_resolution(send_state));
    t4_rx_set_y_resolution(receive_state, t4_tx_get_tx_y_resolution(send_state));
    t4_rx_set_image_width(receive_state, t4_tx_get_tx_image_width(send_state));
    t4_rx_start_page(receive_state);
    end_of_page = T4_DECODE_MORE_DATA;
    while ((len = t4_tx_get(send_state, block, sizeof(block))) > 0)
        end_of_page = t4_rx_put(receive_state, block, len);
    /*endwhile*/
    for (end_marks = 0;  end_of_page != T4_DECODE_OK  &&  end_marks < 5;  end_marks++)
    {
        block[0] = 0;
        end_of_page = t4_rx_put(receive_state, block, 1);
    }
    /*endfor*/
    t4_tx_end_page(send_state);
    t4_rx_end_page(receive_state);

    /* The header text ends with the page number, after the local ident. With
       16 pixel wide glyphs, the last character starts at this pixel. */
    last_char = (int) strlen(send_state->header_text) - 1;
    min_rightmost = last_char*GLYPH_WIDTH;
    printf("    header '%s' (%d chars), rightmost black pixel %d, expected at least %d\n",
           send_state->header_text,
           last_char + 1,
           capture.rightmost_black,
           min_rightmost);
    t4_tx_free(send_state);
    t4_rx_free(receive_state);

    if (capture.rows < capture.header_rows)
    {
        printf("    Decoded only %d rows\n", capture.rows);
        return -1;
    }
    /*endif*/
    if (capture.rightmost_black < min_rightmost  ||  capture.rightmost_black >= PAGE_WIDTH)
    {
        printf("    The page header is cut short\n");
        return -1;
    }
    /*endif*/
    return 0;
}
/*- End of function --------------------------------------------------------*/

int main(int argc, char *argv[])
{
    int failures;

    failures = 0;
    if (send_page("standard (204x98)", 98.0f, 1))
        failures++;
    /*endif*/
    if (send_page("fine (204x196)", 196.0f, 2))
        failures++;
    /*endif*/
    remove(IN_FILE_NAME);
    if (failures)
    {
        printf("Tests failed\n");
        exit(2);
    }
    /*endif*/
    printf("Tests passed\n");
    return 0;
}
/*- End of function --------------------------------------------------------*/
/*- End of file ------------------------------------------------------------*/
