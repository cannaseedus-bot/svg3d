// Quick validation of ISA pipeline
console.log('=== ASX Phase 5 ISA Pipeline Validation ===\n');

// Test 1: Parser exists and compiles
try {
    eval(require('fs').readFileSync('./svg3d_parser.js', 'utf8'));
    console.log('✓ svg3d_parser.js loaded');
    console.log('  - SVG3DParser:', typeof SVG3DParser);
    console.log('  - ISACompiler:', typeof ISACompiler);
} catch (e) {
    console.error('✗ Parser error:', e.message);
    process.exit(1);
}

// Test 2: Executor exists
try {
    eval(require('fs').readFileSync('./isa_executor.js', 'utf8'));
    console.log('✓ isa_executor.js loaded');
    console.log('  - ISAExecutor:', typeof ISAExecutor);
} catch (e) {
    console.error('✗ Executor error:', e.message);
    process.exit(1);
}

// Test 3: Verify class methods exist
const methods = {
    'SVG3DParser': ['parse', 'parseText', 'parseSmart'],
    'ISACompiler': ['compileProgram'],
    'SVG3DProgram': ['addNode', 'addLink', 'addOp', 'getStats'],
    'ISAExecutor': ['execute', 'executeInstruction', 'computeCoherence', 'extractSHBands']
};

let allGood = true;
for (const [className, methodList] of Object.entries(methods)) {
    const cls = eval(className);
    for (const method of methodList) {
        const exists = cls.prototype ? typeof cls.prototype[method] === 'function' : typeof cls[method] === 'function';
        if (!exists) {
            console.error(`✗ ${className}.${method} not found`);
            allGood = false;
        }
    }
    if (allGood) {
        console.log(`✓ ${className} has all required methods`);
    }
}

if (!allGood) {
    process.exit(1);
}

console.log('\n✅ All validations passed!');
console.log('Pipeline is ready for Phase 5 integration.');
