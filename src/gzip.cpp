/*
 * This file is part of custom_glogg, which is based on glogg.
 *
 * glogg is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * glogg is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with glogg.  If not, see <http://www.gnu.org/licenses/>.
 */


#include "gzip.h"

#include <array>
#include <vector>

namespace {

class Inflater
{
  public:
    Inflater( const QByteArray& data, int position, int max_size, QByteArray* out )
        : data_( data ), position_( position ), maxSize_( max_size ), out_( *out ) {}

    bool run()
    {
        bool last = false;
        while ( !last ) {
            last = bits( 1 );
            switch ( bits( 2 ) ) {
                case 0: stored(); break;
                case 1: fixedCodes(); break;
                case 2: dynamicCodes(); break;
                default: error_ = true;
            }
            if ( error_ )
                return false;
        }
        return true;
    }

    // First byte after the compressed data
    int position() const { return position_; }

  private:
    // Canonical Huffman code
    struct Codes {
        std::array<int, 16> count;
        std::vector<int> symbols;

        // Returns false if there are too many codes
        bool build( const int* lengths, int nb )
        {
            count.fill( 0 );
            for ( int i = 0; i < nb; ++i )
                ++count[ lengths[i] ];
            count[0] = 0;

            int left = 1;
            std::array<int, 16> offsets;
            offsets.fill( 0 );
            for ( int length = 1; length < 16; ++length ) {
                left = left * 2 - count[length];
                if ( left < 0 )
                    return false;
                if ( length < 15 )
                    offsets[length + 1] = offsets[length] + count[length];
            }

            symbols.assign( nb, 0 );
            for ( int i = 0; i < nb; ++i )
                if ( lengths[i] )
                    symbols[ offsets[ lengths[i] ]++ ] = i;
            return true;
        }
    };

    int bits( int nb )
    {
        while ( nbBits_ < nb ) {
            if ( position_ >= data_.size() ) {
                error_ = true;
                return 0;
            }
            buffer_ |= static_cast<unsigned>(
                    static_cast<unsigned char>( data_[position_++] ) ) << nbBits_;
            nbBits_ += 8;
        }
        const int value = buffer_ & ( ( 1u << nb ) - 1 );
        buffer_ >>= nb;
        nbBits_ -= nb;
        return value;
    }

    int symbol( const Codes& codes )
    {
        int code = 0, first = 0, index = 0;
        for ( int length = 1; length < 16 && !error_; ++length ) {
            code |= bits( 1 );
            const int count = codes.count[length];
            if ( code - count < first )
                return codes.symbols[ index + code - first ];
            index += count;
            first = ( first + count ) << 1;
            code <<= 1;
        }
        error_ = true;
        return 0;
    }

    void stored()
    {
        buffer_ = 0;
        nbBits_ = 0;
        const int length = bits( 16 );
        const int complement = bits( 16 );
        if ( error_ || length != ( ~complement & 0xffff )
                || length > data_.size() - position_
                || length > maxSize_ - out_.size() ) {
            error_ = true;
            return;
        }
        out_.append( data_.constData() + position_, length );
        position_ += length;
    }

    void fixedCodes()
    {
        int lengths[288];
        for ( int i = 0; i < 288; ++i )
            lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
        Codes literals, distances;
        literals.build( lengths, 288 );
        for ( int i = 0; i < 30; ++i )
            lengths[i] = 5;
        distances.build( lengths, 30 );
        compressed( literals, distances );
    }

    void dynamicCodes()
    {
        static const int order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4,
            12, 3, 13, 2, 14, 1, 15 };

        const int nb_literals = bits( 5 ) + 257;
        const int nb_distances = bits( 5 ) + 1;
        const int nb_lengths = bits( 4 ) + 4;
        if ( nb_literals > 286 || nb_distances > 30 ) {
            error_ = true;
            return;
        }

        int lengths[320] = {};
        for ( int i = 0; i < nb_lengths; ++i )
            lengths[ order[i] ] = bits( 3 );
        Codes codes;
        if ( error_ || !codes.build( lengths, 19 ) ) {
            error_ = true;
            return;
        }

        int index = 0;
        while ( index < nb_literals + nb_distances ) {
            const int value = symbol( codes );
            if ( error_ )
                return;
            if ( value < 16 ) {
                lengths[index++] = value;
                continue;
            }
            if ( value == 16 && index == 0 ) {
                error_ = true;
                return;
            }
            const int previous = ( value == 16 ) ? lengths[index - 1] : 0;
            int repeat = value == 16 ? 3 + bits( 2 ) :
                value == 17 ? 3 + bits( 3 ) : 11 + bits( 7 );
            if ( index + repeat > nb_literals + nb_distances ) {
                error_ = true;
                return;
            }
            while ( repeat-- )
                lengths[index++] = previous;
        }

        Codes literals, distances;
        if ( !literals.build( lengths, nb_literals )
                || !distances.build( lengths + nb_literals, nb_distances ) ) {
            error_ = true;
            return;
        }
        compressed( literals, distances );
    }

    void compressed( const Codes& literals, const Codes& distances )
    {
        static const int length_base[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15,
            17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195,
            227, 258 };
        static const int length_bits[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1,
            2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
        static const int distance_base[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25,
            33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
            4097, 6145, 8193, 12289, 16385, 24577 };
        static const int distance_bits[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4,
            4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };

        while ( !error_ ) {
            int value = symbol( literals );
            if ( error_ || value == 256 )
                return;
            if ( value < 256 ) {
                if ( out_.size() >= maxSize_ )
                    error_ = true;
                else
                    out_.append( static_cast<char>( value ) );
                continue;
            }

            value -= 257;
            if ( value >= 29 ) {
                error_ = true;
                return;
            }
            const int length = length_base[value] + bits( length_bits[value] );
            const int code = symbol( distances );
            if ( error_ || code >= 30 ) {
                error_ = true;
                return;
            }
            const int distance = distance_base[code] + bits( distance_bits[code] );
            if ( error_ || distance > out_.size() || length > maxSize_ - out_.size() ) {
                error_ = true;
                return;
            }
            for ( int i = 0; i < length; ++i ) {
                const char c = out_.at( out_.size() - distance );
                out_.append( c );
            }
        }
    }

    const QByteArray& data_;
    int position_;
    const int maxSize_;
    QByteArray& out_;
    unsigned buffer_ = 0;
    int nbBits_ = 0;
    bool error_ = false;
};

// Decompress the member starting at position, and move it to the next one
bool gunzipMember( const QByteArray& data, int* start, int max_size, QByteArray* result )
{
    const auto byte = [&data]( int i ) {
        return i < data.size() ? static_cast<unsigned char>( data[i] ) : 0;
    };

    int position = *start;
    if ( data.size() - position < 18 || byte( position ) != 0x1f
            || byte( position + 1 ) != 0x8b || byte( position + 2 ) != 8 )
        return false;

    // Optional fields
    const int flags = byte( position + 3 );
    position += 10;
    if ( flags & 4 )
        position += 2 + byte( position ) + ( byte( position + 1 ) << 8 );
    for ( int flag : { 8, 16 } ) {
        if ( flags & flag ) {
            position = data.indexOf( '\0', position ) + 1;
            if ( position == 0 )
                return false;
        }
    }
    if ( flags & 2 )
        position += 2;

    QByteArray content;
    Inflater inflater( data, position, max_size - result->size(), &content );
    if ( !inflater.run() )
        return false;

    // The end contains the checksum and the size
    const int end = inflater.position() + 4;
    if ( end + 4 > data.size() )
        return false;
    const unsigned size = byte( end ) | ( byte( end + 1 ) << 8 )
        | ( byte( end + 2 ) << 16 ) | ( static_cast<unsigned>( byte( end + 3 ) ) << 24 );
    if ( size != static_cast<unsigned>( content.size() ) )
        return false;

    result->append( content );
    *start = end + 4;
    return true;
}

}

bool gunzip( const QByteArray& data, int max_size, QByteArray* result )
{
    result->clear();

    // The logs are appended to the file as separate members
    int position = 0;
    do {
        if ( !gunzipMember( data, &position, max_size, result ) )
            return false;
    } while ( position < data.size() );

    return true;
}
