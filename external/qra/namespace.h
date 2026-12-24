/* Rename vendored QRA symbols into the wsjtx_ namespace.
 * Force-included when building external/qra and explicitly
 * included by library sources using the QRA headers. */
#ifndef WSJTX_QRA_NAMESPACE_H
#define WSJTX_QRA_NAMESPACE_H

#define _q65_get_alphabet_size wsjtx_q65_get_alphabet_size
#define _q65_get_bits_per_symbol wsjtx_q65_get_bits_per_symbol
#define _q65_get_code_rate wsjtx_q65_get_code_rate
#define _q65_get_codeword_length wsjtx_q65_get_codeword_length
#define _q65_get_message_length wsjtx_q65_get_message_length
#define np_fwht wsjtx_np_fwht
#define pd_argmax wsjtx_pd_argmax
#define pd_bwdperm wsjtx_pd_bwdperm
#define pd_fwdperm wsjtx_pd_fwdperm
#define pd_imul wsjtx_pd_imul
#define pd_max wsjtx_pd_max
#define pd_memset wsjtx_pd_memset
#define pd_norm wsjtx_pd_norm
#define pd_uniform wsjtx_pd_uniform
#define q65_check_llh wsjtx_q65_check_llh
#define q65_decode wsjtx_q65_decode
#define q65_decode_fullaplist wsjtx_q65_decode_fullaplist
#define q65_encode wsjtx_q65_encode
#define q65_esnodb wsjtx_q65_esnodb
#define q65_esnodb_fastfading wsjtx_q65_esnodb_fastfading
#define q65_free wsjtx_q65_free
#define q65_init wsjtx_q65_init
#define q65_intrinsics wsjtx_q65_intrinsics
#define q65_intrinsics_fastfading wsjtx_q65_intrinsics_fastfading
#define q65_llh wsjtx_q65_llh
#define qra15_65_64_irr_e23 wsjtx_qra15_65_64_irr_e23
#define qra_encode wsjtx_qra_encode
#define qra_extrinsic wsjtx_qra_extrinsic
#define qra_mapdecode wsjtx_qra_mapdecode
#define qra_mfskbesselmetric wsjtx_qra_mfskbesselmetric

#endif
