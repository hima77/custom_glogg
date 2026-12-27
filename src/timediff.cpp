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


#include "timediff.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {
    // Accuracy of the conversion: above, the device was suspended (us)
    const qint64 MAX_ERROR = 100 * 1000;
}

TimeDiff::TimeDiff( const QList<LineTime>& times )
{
    // Use the clock of the kernel if this is the only way to compare all the lines
    bool all_kernel = !times.isEmpty();
    bool all_valid = true;
    for ( const LineTime& time : times ) {
        all_kernel &= time.kernel >= 0 && time.previousBoot == times.first().previousBoot;
        all_valid &= time.valid;
    }
    kernelClock_ = all_kernel && !all_valid;

    for ( int i = 0; i < times.size(); ++i ) {
        if ( kernelClock_ || times[i].valid )
            rows_ << Row{ i, times[i], {}, {} };
        else
            ++nbUnknown_;
    }

    std::stable_sort( rows_.begin(), rows_.end(), [this]( const Row& a, const Row& b ) {
        return kernelClock_ ? a.time.kernel < b.time.kernel : a.time.wall < b.time.wall;
    } );

    for ( int i = 0; i < rows_.size(); ++i ) {
        rows_[i].fromPrevious = duration( rows_[qMax( i - 1, 0 )].time, rows_[i].time );
        rows_[i].fromFirst = duration( rows_[0].time, rows_[i].time );
    }
}

TimeDiff::Duration TimeDiff::duration( const LineTime& from, const LineTime& to ) const
{
    const qint64 wall = ( to.wall - from.wall ) * 1000;
    if ( from.kernel >= 0 && to.kernel >= 0 && from.previousBoot == to.previousBoot ) {
        const qint64 kernel = std::llround( ( to.kernel - from.kernel ) * 1e6 );
        if ( kernelClock_ || std::llabs( wall - kernel ) <= MAX_ERROR )
            return { kernel, true, false };
    }
    return { wall, false, from.converted || to.converted };
}

QString TimeDiff::Duration::toString() const
{
    const qint64 value = std::llabs( us );
    const qint64 minutes = value / 60000000;
    const qint64 rest = value - minutes * 60000000;

    QString text = approximate ? QString( QChar( 0x2248 ) ) : QString();
    if ( us < 0 )
        text += "-";
    if ( minutes >= 60 )
        text += QString( "%1 h " ).arg( minutes / 60 );
    if ( minutes > 0 )
        text += QString( "%1 min " ).arg( minutes % 60 );
    return text + QString( "%1.%2 s" ).arg( rest / 1000000 ).arg(
            precise ? rest % 1000000 : rest % 1000000 / 1000,
            precise ? 6 : 3, 10, QChar( '0' ) );
}
