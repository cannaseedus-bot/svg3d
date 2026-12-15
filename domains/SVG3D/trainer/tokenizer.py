#!/usr/bin/env python3
"""
tokenizer.py — Convert XVM execution traces to binary tokens for GPT-2 training

Input: traces.json from trace_exporter
Output: tokens.bin in gpt2_trainer format

Tokenization strategy:
1. Extract metric sequences from JSON traces
2. Quantize each value [0.0-1.0] → [0-255]
3. Flatten into uint32 token sequence
4. Write binary format: [uint32 n_sequences][uint32 seq_len][uint32 tokens...]
"""

import json
import struct
import argparse
import sys
from pathlib import Path
from typing import List, Tuple


class Tokenizer:
    """Convert trace metrics to quantized token sequences."""

    def __init__(self, num_tokens: int = 256):
        self.num_tokens = num_tokens
        self.traces = []

    def load_traces(self, json_path: str) -> bool:
        """Load traces from JSON file."""
        try:
            with open(json_path, 'r') as f:
                self.traces = json.load(f)
            print(f"[tokenizer] loaded {len(self.traces)} traces", file=sys.stderr)
            return True
        except Exception as e:
            print(f"[tokenizer] error loading {json_path}: {e}", file=sys.stderr)
            return False

    def quantize_value(self, value: float, min_val: float = 0.0, max_val: float = 1.0) -> int:
        """Map value [min_val, max_val] to discrete token [0, num_tokens-1]."""
        # Clamp to range
        v = max(min_val, min(max_val, value))
        # Normalize to [0, 1]
        if max_val == min_val:
            normalized = 0.5
        else:
            normalized = (v - min_val) / (max_val - min_val)
        # Quantize to token
        token = int(normalized * (self.num_tokens - 1))
        return min(token, self.num_tokens - 1)

    def traces_to_tokens(self) -> List[int]:
        """
        Convert trace snapshots to a flat token sequence.
        
        Per-step token layout (13 tokens per step):
        - coherence_token (1)
        - sh_band_tokens (9)
        - node_energy_min_token (1)
        - node_energy_mean_token (1)
        - node_energy_max_token (1)
        """
        tokens = []
        
        for trace in self.traces:
            # Coherence: single value [0.0-1.0]
            coherence_token = self.quantize_value(trace.get('coherence', 0.0))
            tokens.append(coherence_token)
            
            # SH bands: 9 values
            sh_bands = trace.get('sh_bands', [])
            for band_val in sh_bands:
                tokens.append(self.quantize_value(band_val))
            
            # Pad if missing SH bands
            while len(tokens) % 13 < 10:
                tokens.append(0)
            
            # Energy: 3 values
            tokens.append(self.quantize_value(trace.get('node_energy_min', 0.0)))
            tokens.append(self.quantize_value(trace.get('node_energy_mean', 0.0)))
            tokens.append(self.quantize_value(trace.get('node_energy_max', 0.0)))
        
        return tokens

    def save_tokens_bin(self, output_path: str, tokens: List[int]) -> bool:
        """
        Save tokens to binary file in gpt2_trainer format.
        
        Format: [uint32 n_sequences][uint32 seq_len][uint32 tokens...]
        For simplicity, treat entire token sequence as one long sequence.
        """
        try:
            n_sequences = 1
            seq_len = len(tokens)
            
            with open(output_path, 'wb') as f:
                # Write header
                f.write(struct.pack('<I', n_sequences))
                f.write(struct.pack('<I', seq_len))
                
                # Write tokens
                for token in tokens:
                    f.write(struct.pack('<I', token))
            
            file_size = (8 + seq_len * 4) / (1024 * 1024)
            print(f"[tokenizer] saved {seq_len} tokens to {output_path} ({file_size:.2f} MB)", 
                  file=sys.stderr)
            return True
        except Exception as e:
            print(f"[tokenizer] error writing {output_path}: {e}", file=sys.stderr)
            return False

    def validate_tokens_bin(self, bin_path: str) -> bool:
        """Validate that a tokens.bin file can be read correctly."""
        try:
            with open(bin_path, 'rb') as f:
                n_seq_bytes = f.read(4)
                seq_len_bytes = f.read(4)
                
                if len(n_seq_bytes) < 4 or len(seq_len_bytes) < 4:
                    print("[tokenizer] tokens.bin is truncated", file=sys.stderr)
                    return False
                
                n_seq = struct.unpack('<I', n_seq_bytes)[0]
                seq_len = struct.unpack('<I', seq_len_bytes)[0]
                
                print(f"[tokenizer] validation: n_sequences={n_seq}, seq_len={seq_len}", 
                      file=sys.stderr)
                
                # Try reading first token
                token_bytes = f.read(4)
                if len(token_bytes) < 4:
                    print("[tokenizer] cannot read first token", file=sys.stderr)
                    return False
                
                first_token = struct.unpack('<I', token_bytes)[0]
                print(f"[tokenizer] first token: {first_token}", file=sys.stderr)
                
                return True
        except Exception as e:
            print(f"[tokenizer] validation error: {e}", file=sys.stderr)
            return False


def main():
    parser = argparse.ArgumentParser(description="Tokenize XVM traces for GPT-2 training")
    parser.add_argument('--traces', required=True, help='Input traces.json file')
    parser.add_argument('--output', required=True, help='Output tokens.bin file')
    parser.add_argument('--num-tokens', type=int, default=256, 
                       help='Number of quantization bins (default: 256)')
    parser.add_argument('--validate', action='store_true', help='Validate output file')
    parser.add_argument('--seed', type=int, default=42, help='Random seed (for reproducibility)')
    
    args = parser.parse_args()
    
    tokenizer = Tokenizer(num_tokens=args.num_tokens)
    
    # Load traces
    if not tokenizer.load_traces(args.traces):
        return 1
    
    # Convert to tokens
    tokens = tokenizer.traces_to_tokens()
    print(f"[tokenizer] generated {len(tokens)} tokens from {len(tokenizer.traces)} traces",
          file=sys.stderr)
    
    # Save to binary
    if not tokenizer.save_tokens_bin(args.output, tokens):
        return 1
    
    # Optional validation
    if args.validate:
        if not tokenizer.validate_tokens_bin(args.output):
            return 1
    
    print(f"[tokenizer] ✓ tokenization complete", file=sys.stderr)
    return 0


if __name__ == '__main__':
    sys.exit(main())
