"""Python compiler contract: inspect and compile candidates, never execute source."""
import ast
import dis
import json
import symtable
import sys

OPERATIONS = ['parse', 'walk', 'diagnostics', 'transform', 'unparse', 'symtable', 'compile', 'dis', 'literal_eval']


def execute(operation, args):
    if operation == 'capabilities':
        return dict(status='OK', version=sys.version.split()[0], operations=['py.' + op for op in OPERATIONS], semantic_type_checking=False)
    if operation not in OPERATIONS:
        return dict(status='REFUSED', reason='Unknown compiler operation.')
    source, filename = args['source'], args.get('file', 'virtual.py')
    try:
        tree = ast.parse(source, filename=filename)
        if operation == 'diagnostics':
            compile(tree, filename, 'exec')
            result = dict(syntactic=[], total=0, empty=True, semantic_type_checking=False)
        elif operation == 'parse':
            result = dict(ast=ast.dump(tree, include_attributes=True), nodes=sum(1 for _ in ast.walk(tree)))
        elif operation == 'walk':
            result = dict(nodes=[dict(kind=type(n).__name__, line=getattr(n, 'lineno', None)) for n in ast.walk(tree)])
        elif operation in ('transform', 'unparse'):
            class CandidateTransformer(ast.NodeTransformer):
                def visit_Name(self, node):
                    for edit in args.get('edits', []):
                        if edit['type'] == 'rename' and node.id == edit['old']:
                            if not edit['new'].isidentifier():
                                raise ValueError('Rename target must be an identifier.')
                            node.id = edit['new']
                    return node

                def visit_Constant(self, node):
                    for edit in args.get('edits', []):
                        if edit['type'] == 'replace' and node.value == edit['match']:
                            node.value = edit['value']
                    return node
            if operation == 'transform':
                tree = CandidateTransformer().visit(tree)
            result = dict(output=[ast.unparse(ast.fix_missing_locations(tree))], files=1, candidate=True)
        elif operation == 'symtable':
            def shape(table):
                return dict(name=table.get_name(), type=table.get_type(), symbols=[dict(name=s.get_name(), local=s.is_local(), global_scope=s.is_global(), referenced=s.is_referenced()) for s in table.get_symbols()], children=[shape(t) for t in table.get_children()])
            result = dict(table=shape(symtable.symtable(source, filename, 'exec')), semantic_type_checking=False)
        elif operation == 'literal_eval':
            value = ast.literal_eval(source)
            # repr preserves tuples, sets, bytes and complex literals without pretending they are JSON.
            result = dict(value_repr=repr(value), value_type=type(value).__name__)
        else:
            code = compile(tree, filename, 'exec')
            result = dict(candidate=True, executed=False, names=list(code.co_names), locals=code.co_nlocals, bytecode_hex=code.co_code.hex())
            if operation == 'dis':
                result['disassembly'] = dis.Bytecode(code).dis()
        return dict(status='OK', **result)
    except SyntaxError as error:
        diagnostic = dict(message=error.msg, line=error.lineno, column=error.offset)
        return dict(status='OK' if operation == 'diagnostics' else 'ERROR', syntactic=[diagnostic], total=1, empty=False)
    except (ValueError, TypeError, RecursionError) as error:
        return dict(status='ERROR', message=str(error))


if __name__ == '__main__':
    request = json.load(sys.stdin)
    json.dump(execute(request['operation'], request.get('args', {})), sys.stdout)
