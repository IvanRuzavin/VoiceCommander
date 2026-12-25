/****************************************************************************
**
** Copyright (C) 2024 MikroElektronika d.o.o.
** Contact: https://www.mikroe.com/contact
**
** Commercial License Usage
**
** Licensees holding valid commercial NECTO compilers AI licenses may use this
** file in accordance with the commercial license agreement provided with the
** Software or, alternatively, in accordance with the terms contained in
** a written agreement between you and The MikroElektronika Company.
** For licensing terms and conditions see
** https://www.mikroe.com/legal/software-license-agreement.
** For further information use the contact form at
** https://www.mikroe.com/contact.
**
**
** GNU Lesser General Public License Usage
**
** Alternatively, this file may be used for
** non-commercial projects under the terms of the GNU Lesser
** General Public License version 3 as published by the Free Software
** Foundation: https://www.gnu.org/licenses/lgpl-3.0.html.
**
** The above copyright notice and this permission notice shall be
** included in all copies or substantial portions of the Software.
**
** THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
** EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES
** OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
** IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM,
** DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT
** OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE
** OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**
****************************************************************************/
/*!
 * @file  core_header.h
 * @brief Mikroe GCC core header implementation.
 */

#ifndef __MIKROC_CORE_LIB_H__
#define __MIKROC_CORE_LIB_H__

#ifdef __cplusplus
extern "C" {
#endif

#include "delay_parameters.h"

#define ADDRESS_SYSTEM_SCKDIVCR 0x4001E020
#define VALUE_SYSTEM_SCKDIVCR 0x31123333
#define ADDRESS_SYSTEM_SCKDIVCR2 0x4001E024
#define VALUE_SYSTEM_SCKDIVCR2 0x00000000
#define ADDRESS_SYSTEM_SCKSCR 0x4001E026
#define VALUE_SYSTEM_SCKSCR 0x00000005
#define ADDRESS_SYSTEM_PLLCCR 0x4001E028
#define VALUE_SYSTEM_PLLCCR 0x00004F01
#define ADDRESS_SYSTEM_PLLCR 0x4001E02A
#define VALUE_SYSTEM_PLLCR 0x00000000
#define ADDRESS_SYSTEM_MOSCCR 0x4001E032
#define VALUE_SYSTEM_MOSCCR 0x00000000
#define ADDRESS_SYSTEM_HOCOCR 0x4001E036
#define VALUE_SYSTEM_HOCOCR 0x00000000
#define ADDRESS_SYSTEM_HOCOCR2 0x4001E000
#define VALUE_SYSTEM_HOCOCR2 0x00000007
#define ADDRESS_SYSTEM_MOCOCR 0x4001E038
#define VALUE_SYSTEM_MOCOCR 0x00000000
#define ADDRESS_SYSTEM_CKOCR 0x4001E03E
#define VALUE_SYSTEM_CKOCR 0x00000000
#define ADDRESS_SYSTEM_PLL2CCR 0x4001E048
#define VALUE_SYSTEM_PLL2CCR 0x00005F00
#define ADDRESS_SYSTEM_PLL2CR 0x4001E04A
#define VALUE_SYSTEM_PLL2CR 0x00000001
#define ADDRESS_SYSTEM_PLLCCR2 0x4001E04C
#define VALUE_SYSTEM_PLLCCR2 0x00000171
#define ADDRESS_SYSTEM_PLL2CCR2 0x4001E04E
#define VALUE_SYSTEM_PLL2CCR2 0x00000111
#define ADDRESS_SYSTEM_SCICKDIVCR 0x4001E054
#define VALUE_SYSTEM_SCICKDIVCR 0x00000000
#define ADDRESS_SYSTEM_SCICKCR 0x4001E055
#define VALUE_SYSTEM_SCICKCR 0x00000000
#define ADDRESS_SYSTEM_SPICKDIVCR 0x4001E056
#define VALUE_SYSTEM_SPICKDIVCR 0x00000000
#define ADDRESS_SYSTEM_SPICKCR 0x4001E057
#define VALUE_SYSTEM_SPICKCR 0x00000000
#define ADDRESS_SYSTEM_I3CCKDIVCR 0x4001E070
#define VALUE_SYSTEM_I3CCKDIVCR 0x00000000
#define ADDRESS_SYSTEM_I3CCKCR 0x4001E078
#define VALUE_SYSTEM_I3CCKCR 0x00000007
#define ADDRESS_SYSTEM_OPCCR 0x4001E0A0
#define VALUE_SYSTEM_OPCCR 0x00000000
#define ADDRESS_SYSTEM_MOSCWTCR 0x4001E0A2
#define VALUE_SYSTEM_MOSCWTCR 0x00000009
#define ADDRESS_SYSTEM_LOCOCR 0x4001E400
#define VALUE_SYSTEM_LOCOCR 0x00000000
#define ADDRESS_SYSTEM_MOMCR 0x4001EA50
#define VALUE_SYSTEM_MOMCR 0x00000006
#define ADDRESS_SYSTEM_SOSCCR 0x4001EC00
#define VALUE_SYSTEM_SOSCCR 0x00000001
#define ADDRESS_SYSTEM_SOMCR 0x4001EC01
#define VALUE_SYSTEM_SOMCR 0x00000000
#define FOSC_KHZ_VALUE 480000
#define FOSC_KHZ_VALUE_DEFINED
#define R7FA8M1AHECBD
#define MCU_NAME_DEFINED


#ifdef __cplusplus
}
#endif

#endif // __MIKROC_CORE_LIB_H__
